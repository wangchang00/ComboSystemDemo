#include "BackForceComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackForceTest, "GameAnimationSample.HitSystem.BackForce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBackForceTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	auto* Target = World->SpawnActor<AWcCharacter>();
	UBackForceComponent* Component = Target ? Target->BackForceComponent.Get() : nullptr;
	if (!TestNotNull(TEXT("Owner component"), Component))
	{
		return false;
	}
	FBackForceConfig Config;
	Config.Direction = FVector(4, 0, 0);
	Config.Distance = 100.f;
	Config.Duration = 1.f;
	if (!TestTrue(TEXT("Start"), Component->StartBackForce(Config)))
	{
		return false;
	}
	auto Advance = [Component](float Seconds)
	{
		Component->TickComponent(Seconds, LEVELTICK_All, &Component->PrimaryComponentTick);
	};
	const FVector Origin = Target->GetActorLocation();
	Advance(0.5f);
	TestEqual(TEXT("Ease out halfway"), Target->GetActorLocation(), Origin + FVector(75, 0, 0));
	Config.Direction = FVector::ZeroVector;
	TestFalse(TEXT("Reject zero direction"), Component->StartBackForce(Config));

	Config.Direction = FVector::RightVector;
	Config.Transition = EBackForceTransition::Linear;
	Config.Duration = 2.f;
	Component->StartBackForce(Config);
	Advance(0.25f);
	TestEqual(TEXT("Independent curves"), Target->GetActorLocation(), Origin + FVector(93.75, 12.5, 0));
	Advance(0.25f);
	TestEqual(TEXT("First task finishes"), Target->GetActorLocation(), Origin + FVector(100, 25, 0));
	TestTrue(TEXT("Second task still active"), Component->IsComponentTickEnabled());

	Config.Duration = 0.f;
	Config.Direction = -FVector::ForwardVector;
	Component->StartBackForce(Config);
	TestEqual(TEXT("Instant offset"), Target->GetActorLocation(), Origin + FVector(0, 25, 0));
	Advance(1.75f);
	TestEqual(TEXT("Remaining task finishes"), Target->GetActorLocation(), Origin + FVector(0, 100, 0));
	TestFalse(TEXT("Idle after completion"), Component->IsComponentTickEnabled());

	Config.Duration = 1.f;
	Component->StartBackForce(Config);
	Config.Direction = FVector::ForwardVector;
	Component->StartBackForce(Config);
	Advance(0.5f);
	TestEqual(TEXT("Opposite tasks cancel movement"), Target->GetActorLocation(), Origin + FVector(0, 100, 0));
	TestTrue(TEXT("Zero net movement still advances tasks"), Component->IsComponentTickEnabled());
	Advance(0.5f);
	TestFalse(TEXT("Both tasks complete"), Component->IsComponentTickEnabled());

	const FVector Start = Target->GetActorLocation();
	Config.Transition = EBackForceTransition::Spring;
	Component->StartBackForce(Config);
	Advance(0.25f);
	const FVector Quarter = Target->GetActorLocation() - Start;
	TestTrue(TEXT("Critical damping at quarter duration"), FMath::IsNearlyEqual(Quarter.X, 59.3994, 0.001));
	Advance(0.75f);
	TestTrue(TEXT("Spring settles at distance"), Target->GetActorLocation().Equals(Start + FVector(100, 0, 0), 0.001));

	const FVector SecondStart = Target->GetActorLocation();
	Component->StartBackForce(Config);
	Config.Direction = FVector::RightVector;
	Config.SpringDampingRatio = 0.5f;
	Component->StartBackForce(Config);
	for (int32 Frame = 0; Frame < 15; ++Frame)
	{
		Advance(1.f / 60.f);
	}
	const FVector Combined = Target->GetActorLocation() - SecondStart;
	TestTrue(TEXT("Same progress across frame sizes"), FMath::IsNearlyEqual(Combined.X, Quarter.X, 0.001));
	TestTrue(TEXT("Underdamped task overshoots independently"), Combined.Y > 100.);
	Advance(1.f);
	TestTrue(TEXT("Rebound settles"), Target->GetActorLocation().Equals(SecondStart + FVector(100, 100, 0), 0.001));
	TestFalse(TEXT("Springs stop ticking"), Component->IsComponentTickEnabled());
	return true;
}
#endif
