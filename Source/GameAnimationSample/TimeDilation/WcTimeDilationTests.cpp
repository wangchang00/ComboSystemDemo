#include "WcTimeDilationSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameAnimationSample/Data/TableDefine.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcDilationBlendTest, "GameAnimationSample.TimeDilation.Blending",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcDilationBlendTest::RunTest(const FString& Parameters)
{
	FWcTimeDilationTrack Track;
	FWcTimeDilationRequest Request;
	Request.bUntilReleased = true;
	Request.StackPolicy = EWcTimeDilationStackPolicy::Independent;
	UObject* Source = GetTransientPackage();
	Track.Add(Source, Request, 0);
	Request.TimeScale = 0.5f;
	Track.Add(Source, Request, 0);
	TestEqual(TEXT("Slower peer wins"), Track.Resolve(0), 0.25f);

	Request.Priority = 1;
	Request.TimeScale = 0.75f;
	Request.BlendInTime = Request.BlendOutTime = 1.f;
	Track.Add(Source, Request, 0);
	TestEqual(TEXT("Blend from lower layer"), Track.Resolve(0.5), 0.5f);
	TestEqual(TEXT("Priority overrides slower peer"), Track.Resolve(1), 0.75f);
	Track.Entries.Last().Release(0.5, false);
	TestEqual(TEXT("No jump on early release"), Track.Resolve(0.5), 0.5f);
	Track.Entries.Last().Release(0.75, false);
	TestEqual(TEXT("Repeated release does not extend fade"), Track.Resolve(1), 0.375f);
	TestEqual(TEXT("Lower layer resumes"), Track.Resolve(1.5), 0.25f);

	Track.Entries.Reset();
	Request.bUntilReleased = false;
	Request.Duration = 1.f;
	Request.StackPolicy = EWcTimeDilationStackPolicy::Refresh;
	const auto First = Track.Add(Source, Request, 0);
	const auto Second = Track.Add(Source, Request, 1.5);
	TestTrue(TEXT("Refresh keeps handle"), First.Id == Second.Id);
	TestEqual(TEXT("Hold extended"), Track.Resolve(2.25), 0.75f);
	TestEqual(TEXT("Automatic fade"), Track.Resolve(3), 0.875f);
	TestTrue(TEXT("Skipped frames expire"), Track.Entries.Last().Expired(12));
	Track.Entries.Reset();
	const auto Original = Track.Add(Source, Request, 12);
	Request.TimeScale = 0.5f;
	Request.Priority = 2;
	const auto Updated = Track.Add(Source, Request, 13);
	TestTrue(TEXT("Changed settings reuse the existing request"), Updated.Id == Original.Id);
	TestEqual(TEXT("Refresh applies new scale"), Track.Resolve(13), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcDilationWorldTest, "GameAnimationSample.TimeDilation.World",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcDilationWorldTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* System = World->GetSubsystem<UWcTimeDilationSubsystem>();
	if (!TestNotNull(TEXT("Subsystem created"), System)) return false;
	AActor* Source = World->SpawnActor<AActor>();
	AActor* Target = World->SpawnActor<AActor>();
	if (!Source || !Target) return false;
	auto* Settings = World->GetWorldSettings();
	Settings->SetTimeDilation(0.8f);
	Target->CustomTimeDilation = 0.9f;

	FWcTimeDilationRequest Request;
	Request.bUntilReleased = true;
	const auto Global = System->RequestTimeDilation(Source, Request);
	TestEqual(TEXT("World baseline"), Settings->TimeDilation, 0.2f);
	Request.Scope = EWcTimeDilationScope::Actor;
	TestFalse(TEXT("Missing target rejected"), System->RequestTimeDilation(Source, Request).Id.IsValid());
	Request.bUntilReleased = false;
	Request.Duration = 0.06f;
	const auto Local = System->RequestTimeDilation(Source, Request, Target);
	TestEqual(TEXT("Local baseline"), Target->CustomTimeDilation, 0.225f);
	System->Tick(1.f);
	TestTrue(TEXT("Frozen clock preserves duration"), System->IsTimeDilationActive(Local));
	World->RealTimeSeconds += 5.0;
	System->Tick(0.f);
	TestTrue(TEXT("Pause does not consume duration"), System->IsTimeDilationActive(Local));
	World->AudioTimeSeconds += 0.059;
	World->RealTimeSeconds += 0.059;
	System->Tick(0.f);
	TestTrue(TEXT("Active at 59 unpaused milliseconds"), System->IsTimeDilationActive(Local));
	World->AudioTimeSeconds += 0.002;
	World->RealTimeSeconds += 0.002;
	System->Tick(0.0004f);
	TestFalse(TEXT("Expired at 61 unpaused milliseconds despite world dilation"), System->IsTimeDilationActive(Local));
	TestEqual(TEXT("Local restored"), Target->CustomTimeDilation, 0.9f);
	TestTrue(TEXT("World still active"), System->IsTimeDilationActive(Global));

	const auto RemovedTarget = System->RequestTimeDilation(Source, Request, Target);
	Target->Destroy();
	System->Tick(0.f);
	TestFalse(TEXT("Destroyed target drops local track"), System->IsTimeDilationActive(RemovedTarget));
	TestTrue(TEXT("Target cleanup leaves source active"), System->IsTimeDilationActive(Global));
	System->ReleaseAllForSource(Source, true);
	TestEqual(TEXT("World restored"), Settings->TimeDilation, 0.8f);
	Request.Scope = EWcTimeDilationScope::World;
	const auto Replacement = System->RequestTimeDilation(Source, Request);
	System->ReleaseTimeDilation(Global, true);
	TestTrue(TEXT("Stale handle cannot cancel replacement"), System->IsTimeDilationActive(Replacement));
	Request.StackPolicy = EWcTimeDilationStackPolicy::Independent;
	Request.TimeScale = 0.1f;
	const auto Independent = System->RequestTimeDilation(Source, Request);
	TestEqual(TEXT("Independent effect"), Settings->TimeDilation, 0.08f, 0.00001f);
	System->ReleaseTimeDilation(Independent);
	TestEqual(TEXT("Release restores surviving peer"), Settings->TimeDilation, 0.2f);
	Settings->SetTimeDilation(0.6f);
	System->Tick(0);
	TestEqual(TEXT("External baseline update"), Settings->TimeDilation, 0.15f);
	Source->Destroy();
	System->Tick(0);
	TestEqual(TEXT("Destroyed source restores new baseline"), Settings->TimeDilation, 0.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcHitTimeDilationTest, "GameAnimationSample.TimeDilation.HitEffect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcHitTimeDilationTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* System = World->GetSubsystem<UWcTimeDilationSubsystem>();
	AActor* Attacker = World->SpawnActor<AActor>();
	AActor* Victim = World->SpawnActor<AActor>();
	AActor* Other = World->SpawnActor<AActor>();
	if (!System || !Attacker || !Victim || !Other) return false;

	FHitEffectTableRow Row;
	TestTrue(TEXT("Existing rows opt out by default"), Row.HitTimeDilations.IsEmpty());
	auto& Entry = Row.HitTimeDilations.AddDefaulted_GetRef();
	Entry.Apply(*System, Attacker, Victim);
	TestEqual(TEXT("Both includes attacker"), Attacker->CustomTimeDilation, 0.1f);
	TestEqual(TEXT("Both includes victim"), Victim->CustomTimeDilation, 0.1f);
	TestEqual(TEXT("Unrelated actor unaffected"), Other->CustomTimeDilation, 1.f);
	World->AudioTimeSeconds += 0.04;
	Entry.Apply(*System, Attacker, Other);
	World->AudioTimeSeconds += 0.03;
	System->Tick(0.f);
	TestEqual(TEXT("Attacker refreshed"), Attacker->CustomTimeDilation, 0.1f);
	TestEqual(TEXT("First victim recovered"), Victim->CustomTimeDilation, 1.f);
	TestEqual(TEXT("Second victim still slowed"), Other->CustomTimeDilation, 0.1f);
	System->ReleaseAllForSource(Attacker, true);

	Entry.Target = EHitTimeDilationTarget::Attacker;
	Entry.TimeScale = 0.4f;
	Entry.Apply(*System, Attacker, Victim);
	TestEqual(TEXT("Attacker only"), Victim->CustomTimeDilation, 1.f);
	Entry.Target = EHitTimeDilationTarget::Victim;
	Entry.TimeScale = 0.2f;
	Entry.Apply(*System, Attacker, Victim);
	TestEqual(TEXT("Victim has own scale"), Victim->CustomTimeDilation, 0.2f);
	TestEqual(TEXT("Attacker keeps its scale"), Attacker->CustomTimeDilation, 0.4f);
	Entry.Target = EHitTimeDilationTarget::World;
	Entry.Apply(*System, Attacker, Victim);
	TestEqual(TEXT("World hit effect"), World->GetWorldSettings()->TimeDilation, 0.2f);
	World->AudioTimeSeconds += 0.07;
	System->Tick(0.f);
	TestEqual(TEXT("World recovered"), World->GetWorldSettings()->TimeDilation, 1.f);
	TestEqual(TEXT("Attacker recovered"), Attacker->CustomTimeDilation, 1.f);
	TestEqual(TEXT("Victim recovered"), Victim->CustomTimeDilation, 1.f);
	return true;
}

#endif
