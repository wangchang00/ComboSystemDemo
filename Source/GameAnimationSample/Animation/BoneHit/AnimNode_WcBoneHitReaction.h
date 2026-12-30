#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNodeBase.h"
#include "WcBoneHitReactionCaculate.h"
#include "AnimNode_WcBoneHitReaction.generated.h"

/** 接在驱动骨架的 Montage Slot 后，使用局部空间姿势。 */
USTRUCT(BlueprintInternalUseOnly)
struct GAMEANIMATIONSAMPLE_API FAnimNode_WcBoneHitReaction : public FAnimNode_Base
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Links")
	FPoseLink Source;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Settings", meta=(PinShownByDefault, ClampMin="0", ClampMax="1"))
	float Alpha = 1.f;

	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;
	virtual void Initialize_AnyThread(const FAnimationInitializeContext& Context) override;
	virtual void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override;
	virtual void Update_AnyThread(const FAnimationUpdateContext& Context) override;
	virtual void Evaluate_AnyThread(FPoseContext& Output) override;
	virtual void GatherDebugData(FNodeDebugData& DebugData) override;

private:
	FWcBoneHitRotations Snapshot;
};
