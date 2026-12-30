#include "WcBoneHitResponse.h"

double FWcBoneHitResponse::SampleSpring(double Age, float Duration) const
{
	// 归一化时间让回弹与帧率无关。约 10.2% 时达峰，1/3 时首次回正，之后反向衰减。
	const double Phase = 3.0 * UE_DOUBLE_PI * Age / Duration;
	return 2.36 * FMath::Exp(-.7 * Phase) * FMath::Sin(Phase);
}

void FWcBoneHitResponse::AccumulateImpulse(FWcBoneHitDeltas& Deltas, const FWcBoneHitImpulse& Impulse, const FVector& Rotation) const
{
	Deltas.Direct.FindOrAdd(Impulse.Bone, FVector::ZeroVector) += Rotation;
	if (bDirectOnly) return;

	// 按受力源记录扣除量，合并同骨骼的多次受击后仍能区分各个截断节点。
	for (const auto& Reduction : Impulse.Reductions)
	{
		auto& Removed = Deltas.Removed.FindOrAdd(Reduction.Key);
		Removed.FindOrAdd(Impulse.Bone, FVector::ZeroVector) += Rotation * Reduction.Value;
	}
}

FWcBoneHitRotations::FPositionLayer& FWcBoneHitResponse::FindOrAddPositionLayer(
	const TSharedPtr<const FWcBoneHitRotations::FWeights>& Weights)
{
	// 同一次命中的 Link 通常共享指针，不同命中但规则相同时也只需求解一层。
	for (auto& Layer : OutRotations.PositionLayers)
	{
		if (Layer.Weights == Weights || Layer.Weights->OrderIndependentCompareEqual(*Weights)) return Layer;
	}
	auto& Layer = OutRotations.PositionLayers.AddDefaulted_GetRef();
	Layer.Weights = Weights;
	return Layer;
}

void FWcBoneHitResponse::LimitRotations(float MaxBoneAngle)
{
	const double Limit = FMath::DegreesToRadians(FMath::Clamp(MaxBoneAngle, 0.f, 90.f));
	OutRotations.Limit = Limit;
	for (auto& Pair : OutRotations.Direct)
	{
		// 先叠加后限幅。各位置层和继承扣除量按相同比例缩放，避免抵消量超过实际旋转。
		if ((!OutRotations.Removed.IsEmpty() || !OutRotations.PositionLayers.IsEmpty()) && Pair.Value.SizeSquared() > Limit * Limit)
		{
			const double Ratio = Limit / Pair.Value.Size();
			auto ScaleRemoved = [&](FWcBoneHitDeltas& Deltas)
			{
				for (auto& Rule : Deltas.Removed)
					if (auto* Value = Rule.Value.Find(Pair.Key)) *Value *= Ratio;
			};
			ScaleRemoved(OutRotations);
			for (auto& Layer : OutRotations.PositionLayers)
			{
				if (auto* Value = Layer.Direct.Find(Pair.Key)) *Value *= Ratio;
				ScaleRemoved(Layer);
			}
		}
		Pair.Value = Pair.Value.GetClampedToMaxSize(Limit);
	}
}

void FWcBoneHitResponse::Sample(TConstArrayView<FWcBoneHitImpulse> Impulses, double Time, float MaxBoneAngle)
{
	OutRotations.Reset();
	for (int32 Index = Impulses.Num() - 1; Index >= 0; --Index)
	{
		const FWcBoneHitImpulse& Impulse = Impulses[Index];
		const double Age = Time - Impulse.Start;
		if (Age <= 0.0 || Impulse.IsExpired(Time)) continue;

		const FVector Rotation = Impulse.Rotation * SampleSpring(Age, Impulse.Duration);
		AccumulateImpulse(OutRotations, Impulse, Rotation);
		if (!Impulse.PositionWeights)
		{
			OutRotations.bHasUnrestrictedHits = true;
		}
		else if (!bDirectOnly)
		{
			auto& Layer = FindOrAddPositionLayer(Impulse.PositionWeights);
			AccumulateImpulse(Layer, Impulse, Rotation);
		}
	}
	LimitRotations(MaxBoneAngle);
}
