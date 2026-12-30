#include "WcBoneHitForceSolver.h"

#include "WcBoneHitReactionConfig.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

FVector FWcBoneHitForceSolver::GetAttackDirection(const FDamageHitContext& Context, const AActor& Target)
{
	// 初始重叠可能没有扫掠长度，依次回退到攻防双方连线、反向接触法线。
	const FHitResult& Hit = Context.Hit;
	FVector Direction = Hit.TraceEnd - Hit.TraceStart;
	if (Direction.IsNearlyZero() && IsValid(Context.Attacker))
	{
		Direction = Target.GetActorLocation() - Context.Attacker->GetActorLocation();
	}
	return Direction.GetSafeNormal(UE_SMALL_NUMBER, -Hit.ImpactNormal);
}

void FWcBoneHitForceSolver::AppendImpulses(const USkeletalMeshComponent& Mesh, const FWcBoneHitRegion& Region,
	const FVector& Point, const FVector& Direction, float Scale, double Time, TArray<FWcBoneHitImpulse>& Impulses
#if WITH_EDITOR
	, TMap<FName, FWcBoneHitJointDebug>* DebugJoints
#endif
)
{
	// Bend 提供整体倾倒方向，接触点产生的 Torque 只修正旋转轴，角度仍由配置控制。
	constexpr double MaxLeverCm = 25.0;
	constexpr double TorqueScale = 0.65;
	const FVector Up = Mesh.GetUpVector();
	const FVector Forward = Mesh.GetOwner() ? Mesh.GetOwner()->GetActorForwardVector() : Mesh.GetRightVector();
	const FVector Force = Direction.GetSafeNormal();
	const FVector Bend = FVector::CrossProduct(Up, Force) + FVector::CrossProduct(Forward, Up) * FVector::DotProduct(Force, Up);
	const double Angle = FMath::DegreesToRadians(Region.PeakAngle * Scale);

	// 同一次命中的所有 Link 共享只读位置权重。重复规则与编辑器保持一致，优先采用第一项。
	TMap<FName, float> Inheritance;
	TSharedPtr<FWcBoneHitRotations::FWeights> Positions;
	for (const auto& Rule : Region.InheritanceOverrides)
	{
		if (Rule.Bone.IsNone() || Inheritance.Contains(Rule.Bone) || Mesh.GetBoneIndex(Rule.Bone) == INDEX_NONE) continue;
		Inheritance.Add(Rule.Bone, FMath::Clamp(Rule.InheritWeight, 0.f, 1.f));
		if (Rule.PositionInheritWeight < 1.f)
		{
			if (!Positions) Positions = MakeShared<FWcBoneHitRotations::FWeights>();
			Positions->Add(Rule.Bone, FMath::Max(0.f, Rule.PositionInheritWeight));
		}
	}
	for (const FWcBoneHitLink& Link : Region.Links)
	{
		if (Link.Weight <= 0.f || Mesh.GetBoneIndex(Link.Bone) == INDEX_NONE) continue;
		// 初始重叠时接触点可能位于检测体中心，限制力臂后再转回组件空间，避免模型缩放改变轴向。
		const FVector Lever = (Point - Mesh.GetBoneLocation(Link.Bone)).GetClampedToMaxSize(MaxLeverCm);
		const FVector Torque = FVector::CrossProduct(Lever, Force) / MaxLeverCm;
		const FVector Axis = Mesh.GetComponentTransform().InverseTransformVectorNoScale((Bend + Torque * TorqueScale).GetSafeNormal());
#if WITH_EDITOR
		if (DebugJoints) DebugJoints->Add(Link.Bone, FWcBoneHitJointDebug{Lever, Axis});
#endif
		auto& Impulse = Impulses.Add_GetRef({Link.Bone, Axis * (Angle * Link.Weight), Time + Link.Delay, Region.RecoveryTime});
		Impulse.PositionWeights = Positions;
		// 本级只扣除上游传到这里的部分。连续两个 0.5 继承节点依次扣除原始旋转的 0.5 和 0.25。
		// 规则不抵消节点自身的直接受击，也不影响兄弟分支。
		for (const auto& Rule : Inheritance)
		{
			if (Rule.Key == Link.Bone || Rule.Value >= 1.f) continue;
			float Removed = 1.f - Rule.Value;
			FName Parent = Mesh.GetParentBone(Rule.Key);
			while (Removed > 0.f && !Parent.IsNone() && Parent != Link.Bone)
			{
				Removed *= Inheritance.FindRef(Parent, 1.f);
				Parent = Mesh.GetParentBone(Parent);
			}
			if (Parent == Link.Bone && Removed > 0.f) Impulse.Reductions.Emplace(Rule.Key, Removed);
		}
	}
}
