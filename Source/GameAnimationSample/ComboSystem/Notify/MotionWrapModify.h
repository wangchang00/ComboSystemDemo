#pragma once

#include "CoreMinimal.h"
#include "AnimNotifyState_MotionWarping.h"
#include "RootMotionModifier.h"
#include "MotionWrapModify.generated.h"

UCLASS(meta=(DisplayName="攻击吸附"))
class GAMEANIMATIONSAMPLE_API UMotionWrapModify_AttackAttraction : public URootMotionModifier
{
	GENERATED_BODY()

public:
	/** 闪避等纯输入动作可关闭此项，锁定中也只使用移动输入。 */
	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="使用锁定目标"))
	bool bUseLockedTarget = true;

	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="输入死区", meta=(ClampMin="0", ClampMax="1"))
	float DeadZone = 0.15f;

	/** 每秒允许转过的最大角度。设为 0 时，有效输入下不转向。 */
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="最大转向速度（度/秒）", meta=(ClampMin="0"))
	float MaxTurnSpeed = 720.f;

	/** 锁定时用朝向目标的水平位移替换动画水平位移，保留动画高度。 */
	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="修正锁定位移"))
	bool bCorrectTranslation = true;

	/** 角色与目标中心的水平距离，进入此范围后不再前进。 */
	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="停靠距离", Units="cm", ClampMin="0", EditCondition="bCorrectTranslation"))
	float StopDistance = 120.f;

	/** 超出此距离只修正朝向，保留原动画位移。 */
	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="最大吸附距离", Units="cm", ClampMin="0", EditCondition="bCorrectTranslation"))
	float MaxAttractionDistance = 300.f;

	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="最大吸附速度", Units="cm/s", ClampMin="0", EditCondition="bCorrectTranslation"))
	float MaxAttractionSpeed = 800.f;

	/** 锁定时胶囊遇到阻挡，停止本次通知剩余的水平位移，仍可转向。 */
	UPROPERTY(EditAnywhere, Category="Combo|Attraction", meta=(DisplayName="碰撞停止"))
	bool bStopOnCollision = true;

	virtual FTransform ProcessRootMotion(const FTransform& InRootMotion, float DeltaSeconds) override;

private:
	bool bBlocked = false;
};

/** 锁定时持续朝向目标，未锁定时按移动输入转向。 */
UCLASS(meta=(DisplayName="攻击吸附"))
class GAMEANIMATIONSAMPLE_API UAnimNotifyState_MotionWrapModify : public UAnimNotifyState_MotionWarping
{
	GENERATED_BODY()

public:
	UAnimNotifyState_MotionWrapModify(const FObjectInitializer& ObjectInitializer);
	virtual FString GetNotifyName_Implementation() const override { return TEXT("攻击吸附"); }
};
