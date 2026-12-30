#pragma once

#include "CoreMinimal.h"
#include "WcBoneHitReactionTypes.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"

class UWcBoneHitReactionConfig;
struct FCompactPose;

/** 持有当前角色的冲量，协调命中、采样和姿势求解。时间由调用方提供。 */
class GAMEANIMATIONSAMPLE_API FWcBoneHitReactionCaculate
{
public:
#if WITH_EDITOR
	using FJointDebug = FWcBoneHitJointDebug;
#endif
	static FVector GetAttackDirection(const FDamageHitContext& Context, const AActor& Target);
	void AddHit(const USkeletalMeshComponent& Mesh, const UWcBoneHitReactionConfig& Config,
		FName Bone, const FVector& Point, const FVector& Direction, EHitImpact Impact, double Time
#if WITH_EDITOR
		, TMap<FName, FJointDebug>* DebugJoints = nullptr
#endif
	);
	/** 运行时向前采样，清理已结束的冲量。 */
	void Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly = false);
	/** 只读采样。编辑器反复拖动时间轴时允许回到更早的时间。 */
	void SampleAtTime(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly = false) const;

	bool HasPendingImpulses(double Time) const;
	void Reset() { Impulses.Reset(); }

	static void ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha);

private:
	TArray<FWcBoneHitImpulse> Impulses;
};
