#pragma once

#include "WcBoneHitReactionTypes.h"

struct FDamageHitContext;
struct FWcBoneHitRegion;
class AActor;
class USkeletalMeshComponent;

/** 游戏线程。把世界空间的命中点和攻击方向转换为各个 Link 的冲量。 */
struct FWcBoneHitForceSolver
{
	static FVector GetAttackDirection(const FDamageHitContext& Context, const AActor& Target);
	static void AppendImpulses(const USkeletalMeshComponent& Mesh, const FWcBoneHitRegion& Region,
		const FVector& Point, const FVector& Direction, float Scale, double Time, TArray<FWcBoneHitImpulse>& Impulses
#if WITH_EDITOR
		, TMap<FName, FWcBoneHitJointDebug>* DebugJoints
#endif
	);
};
