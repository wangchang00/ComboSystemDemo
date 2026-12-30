#pragma once

#include "CoreMinimal.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionCaculate.h"

struct FWcHitBoneReading
{
	FName Bone;
	double PeakTime = 0.;
	double Peak = 0.;
	double Current = 0.;
	double Inherited = 0.;
	double Compensation = 0.;
	float InheritWeight = 1.f;
	float PositionWeight = 1.f;
	FVector ParentPoint = FVector::ZeroVector;
	FVector UncorrectedPoint = FVector::ZeroVector;
	double Displacement = 0.;
	double CorrectionDistance = 0.;
	double BaseLength = 0.;
	double CurrentLength = 0.;
	double LengthChange = 0.;
	bool bOverride = false;
	double InheritedPoseAngle = 0.;
	double SignedRadians = 0.;
	bool bAtLimit = false;
	bool bLimited = false;
	bool bMissing = false;
};

// 预览持有一次命中，拖动时间轴和峰值测量共用同一组只读冲量。
struct FWcBoneHitPreview
{
	static int32 FindRegion(const USkeletalMesh* Mesh, const UWcBoneHitReactionConfig& Config, FName Bone);
	void Build(const USkeletalMeshComponent& Source, const UWcBoneHitReactionConfig& Config,
		int32 Index, FName HitBone, const FVector& Point, const FVector& Force, EHitImpact Impact);
	void Seek(double Seconds, USkeletalMeshComponent& Source, class UPoseableMeshComponent& Output);

	TArray<FWcHitBoneReading> Readings;
	TMap<FName, FWcBoneHitReactionCaculate::FJointDebug> Joints;
	FString Warning;
	double Duration = 0.;
	double Position = 0.;
	double PeakTime = 0.;

private:
	FWcBoneHitReactionCaculate Hit;
	float Limit = 0.f;
};
