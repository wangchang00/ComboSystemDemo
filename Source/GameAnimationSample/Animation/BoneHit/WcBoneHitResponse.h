#pragma once

#include "WcBoneHitReactionTypes.h"

/** 在指定时刻生成一份快照。时间单位为秒，输入角度上限为度，输出旋转向量长度为弧度。 */
class FWcBoneHitResponse
{
public:
	FWcBoneHitResponse(FWcBoneHitRotations& Out, bool bInDirectOnly)
		: OutRotations(Out), bDirectOnly(bInDirectOnly) {}

	void Sample(TConstArrayView<FWcBoneHitImpulse> Impulses, double Time, float MaxBoneAngle);

private:
	double SampleSpring(double Age, float Duration) const;
	void AccumulateImpulse(FWcBoneHitDeltas& Deltas, const FWcBoneHitImpulse& Impulse, const FVector& Rotation) const;
	FWcBoneHitRotations::FPositionLayer& FindOrAddPositionLayer(const TSharedPtr<const FWcBoneHitRotations::FWeights>& Weights);
	void LimitRotations(float MaxBoneAngle);

	FWcBoneHitRotations& OutRotations;
	bool bDirectOnly;
};
