#include "HitDebugSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SkeletalMeshComponent.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/HitSystem/DamageCalculateComponent.h"
#include "GameAnimationSample/HitSystem/DamageShapeComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitObservationTest, "GameAnimationSample.HitSystem.Observation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHitObservationTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	auto* Debug = World->GetSubsystem<UHitDebugSubsystem>();
	auto* Source = World->SpawnActor<AWcCharacter>();
	auto* Target = World->SpawnActor<AWcCharacter>(FVector(300, 0, 0), FRotator::ZeroRotator);
	if (!Debug || !Source || !Target)
	{
		return false;
	}

	Target->ASCComponent->InitAbilityActorInfo(Target, Target);
	Target->ASCComponent->AddAttributeSetSubobject(Target->AttributeSet);
	Target->DamageHitProcessComponent->bBlocking = true;
	Target->DamageCaculateComponent->Armor = 2.f;
	auto* Trace = Source->DamageShapeComponent.Get();
	const UDamageShapeComponent::FWindowKey Key(Source->GetMesh(), Trace, 7);
	Source->GetMesh()->SetWorldLocation(Target->GetActorLocation());
	Trace->BeginShapeTrace(Key, {FDamageTraceBody()}, NAME_None, 40.f);
	TArray<UHitDebugSubsystem::FWindowInfo> Windows;
	UHitDebugSubsystem::GetWindows(*Trace, Windows);
	if (!TestEqual(TEXT("Active window"), Windows.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Unique targets"), Windows[0].Targets, 1);
	Trace->EndShapeTrace(Key);
	UHitDebugSubsystem::GetWindows(*Trace, Windows);
	TestTrue(TEXT("No ended windows"), Windows.IsEmpty());

	const auto& Records = Debug->GetHistory();
	if (!TestEqual(TEXT("One observed hit"), Records.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Applied damage"), Records.Last().Applied, 8.f);
	TestEqual(TEXT("Before"), Records.Last().HealthBefore.Get(-1.f), 100.f);
	TestEqual(TEXT("After"), Records.Last().HealthAfter.Get(-1.f), 92.f);
	TestNotNull(TEXT("Reaction diagnostics"), Debug->LastReaction(Target->DamageHitProcessComponent));

	FDamageHitContext Context;
	Context.Attacker = Source;
	Context.Hit = FHitResult(Target, Target->GetMesh(), Target->GetActorLocation(), FVector::UpVector);
	Context.HitEffectId = TEXT("RejectedEffect");
	Target->DamageHitProcessComponent->bInvulnerable = true;
	Target->DamageHitProcessComponent->ProcessHit(Context);
	TestEqual(TEXT("Rejection recorded"), Records.Last().Result, FString(TEXT("无敌")));
	TestEqual(TEXT("Source ID preserved"), Records.Last().EffectId, Context.HitEffectId);

	Target->DamageHitProcessComponent->bInvulnerable = false;
	Context.HitEffectId = NAME_None;
	Context.Impact = EHitImpact::Heavy;
	Context.BaseDamage = 40.f;
	Target->DamageHitProcessComponent->ProcessHit(Context);
	TestEqual(TEXT("Impact recorded"), Records.Last().Impact, Context.Impact);
	Debug->Clear();
	Debug->bPaused = true;
	TestEqual(TEXT("Pause does not prevent damage"), Target->DamageHitProcessComponent->ProcessHit(Context), 8.f);
	TestTrue(TEXT("History remains empty"), Records.IsEmpty());
	return true;
}
#endif
