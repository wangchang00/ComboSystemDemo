#include "WcBoneHitPoseSolver.h"

#include "BonePose.h"

void FWcBoneHitPoseSolver::ApplyHitRotations(FCompactPose& Pose, const FWcBoneHitRotations& Deltas) const
{
	if (Deltas.Direct.IsEmpty() || Alpha <= 0.f) return;

	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const auto BoneName = [&](FCompactPoseBoneIndex Index)
	{
		return Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(Index).GetInt());
	};
	const auto Delta = [Scale = double(FMath::Min(Alpha, 1.f)), Limit = Deltas.Limit](FVector V)
	{
		if (V.IsNearlyZero()) return FQuat::Identity;
		const double Angle = V.Size();
		return FQuat(V / Angle, FMath::Min(Angle, Limit) * Scale);
	};
	// 先改子骨骼，求父空间时读取的仍是原始姿势。遍历紧凑姿势会自动跳过 LOD 裁掉的骨骼。
	for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndexReverse())
	{
		const FName Name = BoneName(Index);
		const FVector* Rotation = Deltas.Direct.Find(Name);
		const auto* Rule = Deltas.Removed.IsEmpty() ? nullptr : Deltas.Removed.Find(Name);
		if (!Rule && (!Rotation || Rotation->IsNearlyZero())) continue;

		FQuat ParentRotation = FQuat::Identity;
		FQuat Incoming = FQuat::Identity, Filtered = FQuat::Identity;
		FWcBoneHitRotations::FRotations Upstream;
		for (auto Parent = Pose.GetParentBoneIndex(Index); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
		{
			ParentRotation = Pose[Parent].GetRotation() * ParentRotation;
			if (!Rule) continue;
			// 四元数乘法不可交换。两条链都按从根到子骨骼的顺序合成，分别表示本级过滤前后的旋转。
			const FName Ancestor = BoneName(Parent);
			if (const FVector* Direct = Deltas.Direct.Find(Ancestor))
			{
				const FVector Passed = *Direct - Upstream.FindRef(Ancestor, FVector::ZeroVector);
				Incoming = Delta(Passed) * Incoming;
				Filtered = Delta(Passed - Rule->FindRef(Ancestor, FVector::ZeroVector)) * Filtered;
			}
			if (const auto* Previous = Deltas.Removed.Find(Ancestor))
			{
				for (const auto& Pair : *Previous) Upstream.FindOrAdd(Pair.Key, FVector::ZeroVector) += Pair.Value;
			}
		}
		FQuat Local = FQuat::Identity;
		if (Rotation && !Rotation->IsNearlyZero())
		{
			const double Angle = Rotation->Size();
			// 快照以 Mesh 为坐标系，而 FCompactPose 存储相对父骨骼的旋转。
			const FVector LocalAxis = ParentRotation.UnrotateVector(*Rotation / Angle);
			Local = FQuat(LocalAxis, Angle * FMath::Min(Alpha, 1.f));
		}
		if (Rule)
		{
			// Incoming * Correction = Filtered。先把补偿转入父空间，再保留本关节自己的旋转。
			const FQuat Correction = Incoming.Inverse() * Filtered;
			Local = ParentRotation.Inverse() * Correction * ParentRotation * Local;
		}
		Pose[Index].SetRotation((Local * Pose[Index].GetRotation()).GetNormalized());
	}
}

void FWcBoneHitPoseSolver::BuildComponents(const FCompactPose& Local, TArray<FTransform>& Components) const
{
	Components.SetNumUninitialized(Local.GetNumBones());
	for (const auto Index : Local.ForEachBoneIndex())
	{
		const auto Parent = Local.GetParentBoneIndex(Index);
		Components[Index.GetInt()] = Parent.IsValid() ? Local[Index] * Components[Parent.GetInt()] : Local[Index];
	}
}

// 父关节本身也会转动，不能简单相减世界空间偏移。按排除的冲量层缓存本次求值的组件空间姿势。
const TArray<FTransform>& FWcBoneHitPoseSolver::ComponentsFor(const FCompactPose& Base, const TArray<int32>& Excluded)
{
	if (Excluded.IsEmpty()) return Full;
	for (const auto& Item : Cache)
		if (Item.Excluded == Excluded) return Item.Components;

	auto& Item = Cache.AddDefaulted_GetRef();
	Item.Excluded = Excluded;
	// 所有受力都已排除时，直接使用原始姿势。
	if (!Rotations.bHasUnrestrictedHits && Excluded.Num() == Rotations.PositionLayers.Num())
	{
		BuildComponents(Base, Item.Components);
		return Item.Components;
	}
	// 排除指定层时同时减掉其继承扣除量。相反方向的冲量可能原本互相抵消，排除后需重新限幅。
	const auto& Layers = Rotations.PositionLayers;
	FWcBoneHitRotations Filtered;
	Filtered.Direct = Rotations.Direct;
	Filtered.Removed = Rotations.Removed;
	Filtered.Limit = Rotations.Limit;
	for (int32 L : Excluded)
	{
		for (const auto& Pair : Layers[L].Direct) Filtered.Direct[Pair.Key] -= Pair.Value;
		for (const auto& Rule : Layers[L].Removed)
			for (const auto& Pair : Rule.Value) Filtered.Removed[Rule.Key][Pair.Key] -= Pair.Value;
	}
	for (auto& Pair : Filtered.Direct)
	{
		const double Size = Pair.Value.Size();
		if (Size <= Filtered.Limit) continue;
		const double Ratio = Filtered.Limit / Size;
		Pair.Value *= Ratio;
		for (auto& Rule : Filtered.Removed)
			if (auto* Value = Rule.Value.Find(Pair.Key)) *Value *= Ratio;
	}
	FCompactPose Scratch;
	Scratch.SetBoneContainer(&Base.GetBoneContainer());
	Scratch.CopyBonesFrom(Base);
	ApplyHitRotations(Scratch, Filtered);
	BuildComponents(Scratch, Item.Components);
	return Item.Components;
}

FWcBoneHitPoseSolver::FPositionGates FWcBoneHitPoseSolver::BuildPositionGates(const FCompactPose& Pose) const
{
	const auto& Layers = Rotations.PositionLayers;
	// 继承规则使用骨骼名，实际姿势按当前 LOD 的 CompactPose 索引访问。
	const auto& Bones = Pose.GetBoneContainer();
	FPositionGates Gates;
	for (int32 L = 0; L < Layers.Num(); ++L)
	{
		for (const auto& Rule : *Layers[L].Weights)
		{
			const int32 MeshIndex = Bones.GetReferenceSkeleton().FindBoneIndex(Rule.Key);
			if (MeshIndex == INDEX_NONE) continue;
			const auto Index = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
			if (!Index.IsValid() || !Pose.GetParentBoneIndex(Index).IsValid()) continue;
			auto& Weights = Gates.FindOrAdd(Index.GetInt());
			if (Weights.IsEmpty()) Weights.Init(1.f, Layers.Num());
			Weights[L] = Rule.Value;
		}
	}
	return Gates;
}

void FWcBoneHitPoseSolver::ApplyPositionGates(FCompactPose& Pose, const FCompactPose& Base, const FPositionGates& Gates)
{
	const auto& Layers = Rotations.PositionLayers;
	TArray<FVector> Offsets;
	Offsets.Init(FVector::ZeroVector, Pose.GetNumBones());
	TArray<float> Weights;
	TArray<int32> Excluded;
	for (const auto Index : Pose.ForEachBoneIndex())
	{
		const int32 Id = Index.GetInt();
		const auto Parent = Pose.GetParentBoneIndex(Index);
		if (!Parent.IsValid()) continue;
		const int32 ParentId = Parent.GetInt();
		Offsets[Id] = Offsets[ParentId];
		const auto* Gate = Gates.Find(Id);
		if (!Gate) continue;
		Weights = *Gate;
		FVector Target = FVector::ZeroVector;
		int32 End = Id;
		for (auto Ancestor = Parent; Ancestor.IsValid(); Ancestor = Pose.GetParentBoneIndex(Ancestor))
		{
			const int32 Start = Ancestor.GetInt();
			const auto* Previous = Gates.Find(Start);
			if (!Previous && Pose.GetParentBoneIndex(Ancestor).IsValid()) continue;
			// 按各层权重切分 [0, 1]，每个区间取一次排除对应冲量后的姿势。
			// 单层时等价于在“排除此层”和“完整受击”两段组件空间位移间做线性插值。
			float Low = 0.f;
			while (Low < 1.f)
			{
				float High = 1.f;
				Excluded.Reset();
				for (int32 L = 0; L < Layers.Num(); ++L)
				{
					if (Weights[L] <= Low) Excluded.Add(L);
					else High = FMath::Min(High, Weights[L]);
				}
				const auto& CS = ComponentsFor(Base, Excluded);
				Target += (CS[End].GetLocation() - CS[Start].GetLocation()) * (double(High) - Low);
				Low = High;
			}
			if (!Previous)
			{
				Target += Full[Start].GetLocation();
				break;
			}
			// 继续向上只衰减更靠近根的骨段，保留下游独立产生的位移。
			for (int32 L = 0; L < Layers.Num(); ++L) Weights[L] *= (*Previous)[L];
			End = Start;
		}
		// 父级已传递的位移不可重复补偿。这里写入局部平移，完全锁定时可能改变骨长。
		const FVector Correction = Target - Full[Id].GetLocation() - Offsets[ParentId];
		if (Correction.IsNearlyZero()) continue;
		const FVector Local = Full[ParentId].InverseTransformVector(Correction);
		Pose[Index].AddToTranslation(Local);
		Offsets[Id] += Full[ParentId].TransformVector(Local);
	}
}

void FWcBoneHitPoseSolver::Apply(FCompactPose& Pose)
{
	if (Rotations.Direct.IsEmpty() || Alpha <= 0.f) return;

	const FPositionGates Gates = BuildPositionGates(Pose);
	if (Gates.IsEmpty())
	{
		// 没有位置继承限制时，不需要复制基础姿势或构建整套组件空间变换。
		ApplyHitRotations(Pose, Rotations);
		return;
	}

	FCompactPose Base;
	Base.SetBoneContainer(&Pose.GetBoneContainer());
	Base.CopyBonesFrom(Pose);
	ApplyHitRotations(Pose, Rotations);
	BuildComponents(Pose, Full);
	Cache.Reset();
	ApplyPositionGates(Pose, Base, Gates);
}
