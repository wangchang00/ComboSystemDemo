#if WITH_DEV_AUTOMATION_TESTS

#include "../ComboSystem/Notify/MotionWrapModify.h"
#include "Animation/AnimMontage.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "GameAnimationSample/Camera/FocusComponent.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "MotionWarpingCharacterAdapter.h"
#include "MotionWarpingComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMotionWrapModifyTest, "GameAnimationSample.ComboSkill.MotionWrapModify",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMotionWrapModifyTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	if (!TestNotNull(TEXT("World"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	auto* Player = World->SpawnActor<AWcPlayerCharacter>();
	if (!TestNotNull(TEXT("Player"), Player))
	{
		return false;
	}
	auto* Warping = NewObject<UMotionWarpingComponent>(Player);
	Warping->CreateOwnerAdapter<UMotionWarpingCharacterAdapter>()->SetCharacter(Player);
	auto* Notify = NewObject<UAnimNotifyState_MotionWrapModify>();
	auto* Modifier = Cast<UMotionWrapModify_AttackAttraction>(Notify->AddRootMotionModifier(Warping, NewObject<UAnimMontage>(), 0.f, 1.f, 0));
	if (!TestNotNull(TEXT("Input modifier instantiated from notify"), Modifier))
	{
		return false;
	}

	const FTransform Original(FRotator(0, 15, 0), FVector(10, 2, 1));
	Modifier->CurrentPosition = 0.5f;
	Player->AddMovementInput(FVector::RightVector, 0.1f, true);
	Player->ConsumeMovementInputVector();
	TestTrue(TEXT("Dead zone preserves root motion"), Modifier->ProcessRootMotion(Original, 0.5f).Equals(Original));

	Player->AddMovementInput(FVector::RightVector, 1.f, true);
	Player->ConsumeMovementInputVector();
	const FTransform Half = Modifier->ProcessRootMotion(Original, 0.5f);
	TestTrue(TEXT("Halfway to right"), Half.Rotator().Equals(FRotator(0, 45, 0)));
	TestTrue(TEXT("Translation preserved"), Half.GetTranslation().Equals(Original.GetTranslation()));

	Player->SetActorRotation(FRotator(0, 170, 0));
	Player->AddMovementInput(FRotator(0, -170, 0).Vector(), 1.f, true);
	Player->ConsumeMovementInputVector();
	Modifier->PreviousPosition = 0.5f;
	Modifier->CurrentPosition = 1.01f;
	const FTransform End = Modifier->ProcessRootMotion(Original, 0.51f);
	TestTrue(TEXT("New direction across yaw boundary"), End.Rotator().Equals(FRotator(0, 20, 0)));

	Modifier->MaxTurnSpeed = 60.f;
	const FTransform Limited = Modifier->ProcessRootMotion(Original, 0.1f);
	TestTrue(TEXT("Final frame respects turn speed"), Limited.Rotator().Equals(FRotator(0, 6, 0)));
	Player->AddMovementInput(FVector::RightVector, 1.f, true);
	Player->ConsumeMovementInputVector();
	const FTransform Left = Modifier->ProcessRootMotion(Original, 0.05f);
	TestTrue(TEXT("Left turn scales with frame time"), Left.Rotator().Equals(FRotator(0, -3, 0)));
	Modifier->MaxTurnSpeed = 0.f;
	TestTrue(TEXT("Zero speed prevents turning"), Modifier->ProcessRootMotion(Original, 0.1f).Rotator().IsNearlyZero());

	Player->ConsumeMovementInputVector();
	TestTrue(TEXT("Release preserves root motion"), Modifier->ProcessRootMotion(Original, 0.51f).Equals(Original));
	Player->SetActorRotation(FRotator::ZeroRotator);
	auto* Target = World->SpawnActor<AWcCharacter>(FVector(0, 400, 0), FRotator::ZeroRotator);
	if (!TestTrue(TEXT("Lock target"), Player->FocusComponent->SetFocusTarget(Target)))
	{
		return false;
	}
	Modifier->MaxTurnSpeed = 720.f;
	Modifier->PreviousPosition = 0.f;
	Modifier->CurrentPosition = 0.5f;
	Modifier->bUseLockedTarget = false;
	TestTrue(TEXT("Input-only windows ignore lock"), Modifier->ProcessRootMotion(Original, 0.5f).Equals(Original));
	Modifier->bUseLockedTarget = true;
	const FTransform Locked = Modifier->ProcessRootMotion(Original, 0.5f);
	TestTrue(TEXT("Track without input"), Locked.Rotator().Equals(FRotator(0, 90, 0)));
	TestTrue(TEXT("Close half the gap, preserve Z"), Locked.GetTranslation().Equals(FVector(0, 140, 1)));
	Target->SetActorLocation(FVector(400, 0, 0));
	Modifier->MaxAttractionSpeed = 100.f;
	TestTrue(TEXT("Follow moving target with speed cap"), Modifier->ProcessRootMotion(Original, 0.1f).GetTranslation().Equals(FVector(10, 0, 1)));
	Modifier->bCorrectTranslation = false;
	TestTrue(TEXT("Rotation only"), Modifier->ProcessRootMotion(Original, 0.5f).GetTranslation().Equals(Original.GetTranslation()));
	Modifier->bCorrectTranslation = true;
	Modifier->MaxAttractionSpeed = 1000.f;
	Modifier->CurrentPosition = 1.f;
	TestTrue(TEXT("Stop short of target"), Modifier->ProcessRootMotion(Original, 0.5f).GetTranslation().Equals(FVector(280, 0, 1)));
	auto* Blocker = World->SpawnActor<ACharacter>(FVector(200, 0, 0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Blocking capsule"), Blocker)) return false;
	const FVector HitStep = Modifier->ProcessRootMotion(Original, 0.5f).GetTranslation();
	TestTrue(TEXT("Stop before obstacle"), HitStep.X > 0 && HitStep.X < 200 && HitStep.Z == 1.);
	Blocker->SetActorEnableCollision(false);
	Target->SetActorLocation(FVector(0, -400, 0));
	const FTransform Stopped = Modifier->ProcessRootMotion(Original, 0.5f);
	TestTrue(TEXT("Stay stopped but keep facing target"), Stopped.GetTranslation().Equals(FVector(0, 0, 1))
		&& Stopped.Rotator().Equals(FRotator(0, -90, 0)));
	Player->FocusComponent->StopFocus();
	TestTrue(TEXT("Unlock restores original motion"), Modifier->ProcessRootMotion(Original, 0.5f).Equals(Original));
	return true;
}

#endif
