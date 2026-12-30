#include "WcBoneHitReactionCaculate.h"

#include "WcBoneHitForceSolver.h"
#include "WcBoneHitPoseSolver.h"
#include "WcBoneHitResponse.h"
#include "WcBoneHitReactionConfig.h"
#include "Components/SkeletalMeshComponent.h"

FVector FWcBoneHitReactionCaculate::GetAttackDirection(const FDamageHitContext& Context, const AActor& Target)
{
	return FWcBoneHitForceSolver::GetAttackDirection(Context, Target);
}

void FWcBoneHitReactionCaculate::AddHit(const USkeletalMeshComponent& Mesh, const UWcBoneHitReactionConfig& Config,
	FName Bone, const FVector& Point, const FVector& Direction, EHitImpact Impact, double Time
#if WITH_EDITOR
	, TMap<FName, FJointDebug>* DebugJoints
#endif
)
{
	const float Scale = Config.ImpactScales.FindRef(Impact);
	if (Scale <= 0.f || Direction.IsNearlyZero()) return;

	const int32 Index = Config.FindRegion(Mesh.GetSkeletalMeshAsset(), Bone);
	if (Index == INDEX_NONE) return;
	const FWcBoneHitRegion& Region = Config.Regions[Index];
	if (Region.RecoveryTime <= 0.f || Region.PeakAngle <= 0.f) return;

	Impulses.RemoveAllSwap([Time](const FWcBoneHitImpulse& I) { return I.IsExpired(Time); });
	FWcBoneHitForceSolver::AppendImpulses(Mesh, Region, Point, Direction, Scale, Time, Impulses
#if WITH_EDITOR
		, DebugJoints
#endif
	);
}

bool FWcBoneHitReactionCaculate::HasPendingImpulses(double Time) const
{
	// 尚未到达响应延迟的骨骼也要保留，否则计时器会提前停下。
	return Impulses.ContainsByPredicate([Time](const FWcBoneHitImpulse& I) { return !I.IsExpired(Time); });
}

void FWcBoneHitReactionCaculate::Sample(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly)
{
	SampleAtTime(Time, MaxBoneAngle, OutRotations, bDirectOnly);
	Impulses.RemoveAllSwap([Time](const FWcBoneHitImpulse& I) { return I.IsExpired(Time); }, EAllowShrinking::No);
}

void FWcBoneHitReactionCaculate::SampleAtTime(double Time, float MaxBoneAngle, FWcBoneHitRotations& OutRotations, bool bDirectOnly) const
{
	FWcBoneHitResponse Response(OutRotations, bDirectOnly);
	Response.Sample(Impulses, Time, MaxBoneAngle);
}

void FWcBoneHitReactionCaculate::ApplyToPose(FCompactPose& Pose, const FWcBoneHitRotations& Rotations, float Alpha)
{
	FWcBoneHitPoseSolver Solver(Rotations, Alpha);
	Solver.Apply(Pose);
}
