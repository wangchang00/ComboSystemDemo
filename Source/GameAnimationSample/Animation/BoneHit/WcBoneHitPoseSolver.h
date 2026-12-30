#pragma once

#include "WcBoneHitReactionTypes.h"

struct FCompactPose;

/** 动画工作线程只读取快照与输入姿势，不访问角色、组件或配置资产。 */
class FWcBoneHitPoseSolver
{
public:
	FWcBoneHitPoseSolver(const FWcBoneHitRotations& InRotations, float InAlpha)
		: Rotations(InRotations), Alpha(InAlpha) {}

	void Apply(FCompactPose& Pose);

private:
	using FPositionGates = TMap<int32, TArray<float>>;
	struct FPositionPose
	{
		TArray<int32> Excluded;
		TArray<FTransform> Components;
	};

	void ApplyHitRotations(FCompactPose& Pose, const FWcBoneHitRotations& Deltas) const;
	void BuildComponents(const FCompactPose& Local, TArray<FTransform>& Components) const;
	FPositionGates BuildPositionGates(const FCompactPose& Pose) const;
	const TArray<FTransform>& ComponentsFor(const FCompactPose& Base, const TArray<int32>& Excluded);
	void ApplyPositionGates(FCompactPose& Pose, const FCompactPose& Base, const FPositionGates& Gates);

	// 一次姿势求值使用一个实例，临时姿势只在本次求值中复用。
	const FWcBoneHitRotations& Rotations;
	float Alpha;
	TArray<FTransform> Full;
	TArray<FPositionPose> Cache;
};
