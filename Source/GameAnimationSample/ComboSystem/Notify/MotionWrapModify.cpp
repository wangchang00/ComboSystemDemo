#include "MotionWrapModify.h"

#include "GameFramework/Pawn.h"
#include "MotionWarpingAdapter.h"

UAnimNotifyState_MotionWrapModify::UAnimNotifyState_MotionWrapModify(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	RootMotionModifier = ObjectInitializer.CreateDefaultSubobject<UMotionWrapModify_ToMoveInput>(this, TEXT("MotionWrapModify"));
}

FTransform UMotionWrapModify_ToMoveInput::ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds)
{
	const UMotionWarpingBaseAdapter* Adapter = GetOwnerAdapter();
	const APawn* Pawn = Adapter ? Cast<APawn>(Adapter->GetActor()) : nullptr;
	if (!IsValid(Pawn) || CurrentPosition <= PreviousPosition || EndTime <= PreviousPosition)
	{
		return InRootMotion;
	}

	const FVector Input = Pawn->GetLastMovementInputVector();
	if (Input.SizeSquared2D() <= FMath::Square(DeadZone))
	{
		return InRootMotion;
	}

	// 按蒙太奇剩余时间分配转角，按实际帧时长限速，避免窗口结束时突然转向。
	const float Alpha = FMath::Min((CurrentPosition - PreviousPosition) / (EndTime - PreviousPosition), 1.f);
	const double YawDelta = FMath::FindDeltaAngleDegrees(Adapter->GetCurrentRotation().Rotator().Yaw, Input.Rotation().Yaw);
	const double MaxYawStep = FMath::Max(0.f, MaxTurnSpeed) * FMath::Max(0.f, DeltaSeconds);

	// 根运动位于网格局部空间，转到角色空间后只替换偏航角。
	const FQuat MeshOffset = Adapter->GetBaseVisualRotationOffset();
	FRotator Rotation = (MeshOffset * InRootMotion.GetRotation() * MeshOffset.Inverse()).Rotator();
	Rotation.Yaw = FMath::Clamp(YawDelta * Alpha, -MaxYawStep, MaxYawStep);
	FTransform Result = InRootMotion;
	Result.SetRotation(MeshOffset.Inverse() * Rotation.Quaternion() * MeshOffset);
	return Result;
}
