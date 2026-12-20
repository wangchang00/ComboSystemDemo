#pragma once

#include "CoreMinimal.h"
#include "AnimNotifyState_MotionWarping.h"
#include "RootMotionModifier.h"
#include "MotionWrapModify.generated.h"

UCLASS(meta=(DisplayName="匹配移动输入方向"))
class GAMEANIMATIONSAMPLE_API UMotionWrapModify_ToMoveInput : public URootMotionModifier
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="输入死区", meta=(ClampMin="0", ClampMax="1"))
	float DeadZone = 0.15f;

	/** 每秒允许转过的最大角度。设为 0 时，有效输入下不转向。 */
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="最大转向速度（度/秒）", meta=(ClampMin="0"))
	float MaxTurnSpeed = 720.f;

	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;
};

/** 在通知窗口内逐帧匹配移动输入方向，无输入时沿用动画根运动。 */
UCLASS(meta=(DisplayName="朝向匹配输入方向 (MotionWrapModify)"))
class GAMEANIMATIONSAMPLE_API UAnimNotifyState_MotionWrapModify : public UAnimNotifyState_MotionWarping
{
	GENERATED_BODY()

public:
	UAnimNotifyState_MotionWrapModify(const FObjectInitializer& ObjectInitializer);
};
