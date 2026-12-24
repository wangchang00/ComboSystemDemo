#include "MotionWrapModify.h"

#include "GameFramework/Pawn.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Camera/FocusComponent.h"
#include "MotionWarpingAdapter.h"

UAnimNotifyState_MotionWrapModify::UAnimNotifyState_MotionWrapModify(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	RootMotionModifier = ObjectInitializer.CreateDefaultSubobject<UMotionWrapModify_AttackAttraction>(this, TEXT("MotionWrapModify"));
}

FTransform UMotionWrapModify_AttackAttraction::ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds)
{
	const UMotionWarpingBaseAdapter* Adapter = GetOwnerAdapter();
	const APawn* Pawn = Adapter ? Cast<APawn>(Adapter->GetActor()) : nullptr;
	if (!IsValid(Pawn) || CurrentPosition <= PreviousPosition || EndTime <= PreviousPosition)
	{
		return InRootMotion;
	}

	const auto* Focus = bUseLockedTarget ? Pawn->FindComponentByClass<UFocusComponent>() : nullptr;
	const AActor* Target = Focus ? Focus->GetFocusTarget() : nullptr;
	const bool bLocked = IsValid(Target);
	const FVector Input = bLocked ? Focus->GetFocusLocation() - Pawn->GetActorLocation() : Pawn->GetLastMovementInputVector();
	if (!bLocked && Input.SizeSquared2D() <= FMath::Square(DeadZone))
	{
		return InRootMotion;
	}

	// 按蒙太奇剩余时间分配转角，按实际帧时长限速，避免窗口结束时突然转向。
	const float Alpha = FMath::Min((CurrentPosition - PreviousPosition) / (EndTime - PreviousPosition), 1.f);
	const FQuat ActorRotation = Adapter->GetCurrentRotation();
	const double YawDelta = Input.SizeSquared2D() <= UE_SMALL_NUMBER ? 0. : FMath::FindDeltaAngleDegrees(ActorRotation.Rotator().Yaw, Input.Rotation().Yaw);
	const double MaxYawStep = FMath::Max(0.f, MaxTurnSpeed) * FMath::Max(0.f, DeltaSeconds);

	// 根运动位于网格局部空间，转到角色空间后只替换偏航角。
	const FQuat MeshOffset = Adapter->GetBaseVisualRotationOffset();
	FRotator Rotation = (MeshOffset * InRootMotion.GetRotation() * MeshOffset.Inverse()).Rotator();
	Rotation.Yaw = FMath::Clamp(bLocked ? YawDelta : YawDelta * Alpha, -MaxYawStep, MaxYawStep);
	FTransform Result = InRootMotion;
	Result.SetRotation(MeshOffset.Inverse() * Rotation.Quaternion() * MeshOffset);
	if (!bLocked)
	{
		return Result;
	}

	const FQuat MeshWorld = ActorRotation * MeshOffset;
	FVector Step = MeshWorld.RotateVector(InRootMotion.GetTranslation());
	const FVector ToTarget = Target->GetActorLocation() - Pawn->GetActorLocation();
	const double Distance = ToTarget.Size2D();
	if (bCorrectTranslation && Distance <= MaxAttractionDistance)
	{
		const double Gap = FMath::Max(0., Distance - StopDistance);
		const double Travel = FMath::Min(Gap * Alpha, double(FMath::Max(0.f, MaxAttractionSpeed * DeltaSeconds)));
		Step = ToTarget.GetSafeNormal2D() * Travel + FVector::UpVector * Step.Z;
	}

	// 在角色移动组件执行滑动前截断位移。阻挡状态只属于当前通知生成的修改器。
	if (bStopOnCollision)
	{
		const auto* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent());
		if (!bBlocked && Capsule && Capsule->IsQueryCollisionEnabled() && Step.SizeSquared2D() > UE_SMALL_NUMBER)
		{
			const FVector Start = Capsule->GetComponentLocation();
			const FVector End = Start + FVector(Step.X, Step.Y, 0.);
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(AttackAttraction), false, Pawn);
			FCollisionResponseParams Responses;
			Capsule->InitSweepCollisionParams(Params, Responses);
			if (Pawn->GetWorld()->SweepSingleByChannel(Hit, Start, End, Capsule->GetComponentQuat(),
				Capsule->GetCollisionObjectType(), Capsule->GetCollisionShape(), Params, Responses))
			{
				bBlocked = true;
				Step.X *= Hit.Time;
				Step.Y *= Hit.Time;
			}
		}
		else if (bBlocked)
		{
			Step.X = Step.Y = 0.;
		}
	}
	Result.SetTranslation(MeshWorld.UnrotateVector(Step));
	return Result;
}
