#pragma once

#include "CoreMinimal.h"

/** 组件空间的旋转向量，长度为弧度。快照不持有 UObject。 */
struct FWcBoneHitDeltas
{
	using FRotations = TMap<FName, FVector>;
	FRotations Direct;
	// 按截断节点、原始受力骨骼分别记录本级扣除量。不同部位可共用同一受力骨骼。
	TMap<FName, FRotations> Removed;
};

struct FWcBoneHitRotations : FWcBoneHitDeltas
{
	// 位置继承规则相同的冲量归入同一层，姿势求解时可独立排除这一层。
	using FWeights = TMap<FName, float>;
	struct FPositionLayer : FWcBoneHitDeltas
	{
		TSharedPtr<const FWeights> Weights;
	};
	TArray<FPositionLayer> PositionLayers;
	bool bHasUnrestrictedHits = false;
	// 与 Direct 一样使用弧度。排除部分冲量后可能需要再次限幅。
	double Limit = UE_DOUBLE_PI;

	void Reset() { Direct.Reset(); Removed.Reset(); PositionLayers.Reset(); bHasUnrestrictedHits = false; }
};

/** 一次命中可为多根骨骼生成冲量。配置在命中时确定，采样期间无需访问资产或 Mesh。 */
struct FWcBoneHitImpulse
{
	FName Bone;
	FVector Rotation; // 组件空间旋转轴乘以峰值角度（弧度）。
	double Start;     // 包含 Link.Delay，与采样使用同一时间源。
	float Duration;
	TArray<TPair<FName, float>> Reductions = {};
	TSharedPtr<const FWcBoneHitRotations::FWeights> PositionWeights = nullptr;

	bool IsExpired(double Time) const { return Time >= Start + Duration; }
};

#if WITH_EDITOR
struct FWcBoneHitJointDebug
{
	FVector Lever; // 世界空间，厘米。
	FVector Axis;  // Mesh 组件空间，单位旋转轴。
};
#endif
