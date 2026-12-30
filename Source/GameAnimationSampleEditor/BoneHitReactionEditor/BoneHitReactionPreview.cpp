#include "BoneHitReactionPreview.h"

#include "BonePose.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionConfig.h"

int32 FWcBoneHitPreview::FindRegion(const USkeletalMesh* Mesh, const UWcBoneHitReactionConfig& Config, FName Bone)
{
	return Config.FindRegion(Mesh, Bone);
}

void FWcBoneHitPreview::Build(const USkeletalMeshComponent& Source, const UWcBoneHitReactionConfig& Config,
	int32 Index, FName HitBone, const FVector& Point, const FVector& Force, EHitImpact Impact)
{
	*this = FWcBoneHitPreview();
	if (!Config.Regions.IsValidIndex(Index))
	{
		Warning = TEXT("请先添加受击部位");
		return;
	}
	const auto& Region = Config.Regions[Index];
	if (HitBone.IsNone() || Source.GetBoneIndex(HitBone) == INDEX_NONE)
	{
		Warning = TEXT("请在「命中骨骼」中指定模型上存在的骨骼");
		return;
	}
	const int32 Match = FindRegion(Source.GetSkeletalMeshAsset(), Config, HitBone);
	if (Match != Index)
	{
		Warning = Match == INDEX_NONE ? TEXT("该骨骼及其父级未配置命中部位")
			: FString::Printf(TEXT("命中骨骼重复，运行时优先使用受击部位 [%d]"), Match);
		return;
	}

	Limit = Config.MaxBoneAngle;
	Hit.AddHit(Source, Config, HitBone, Point, Force, Impact, 0., &Joints);
	for (const auto& Link : Region.Links)
	{
		if (Readings.ContainsByPredicate([&](const auto& Row) { return Row.Bone == Link.Bone; })) continue;
		auto& Row = Readings.AddDefaulted_GetRef();
		Row.Bone = Link.Bone;
		Row.bMissing = Source.GetBoneIndex(Link.Bone) == INDEX_NONE;
	}
	for (const auto& Rule : Region.InheritanceOverrides)
	{
		auto* Row = Readings.FindByPredicate([&](const auto& R) { return R.Bone == Rule.Bone; });
		if (!Row) Row = &Readings.AddDefaulted_GetRef();
		Row->Bone = Rule.Bone;
		Row->bOverride = true;
		Row->bMissing = Source.GetBoneIndex(Rule.Bone) == INDEX_NONE;
		Row->InheritWeight = Region.GetInheritWeight(Rule.Bone);
		Row->PositionWeight = Region.GetInheritWeight(Rule.Bone, true);
	}

	// Measure the runtime response, including coincident links. Sample each link's own
	// interval so long delays cannot hide a short response. No duplicate spring equation.
	FWcBoneHitRotations Raw, Clamped;
	auto Measure = [&](double Time)
	{
		Hit.SampleAtTime(Time, 90.f, Raw, true);
		Hit.SampleAtTime(Time, Limit, Clamped, true);
		for (auto& Row : Readings)
		{
			const double Angle = FMath::RadiansToDegrees(Clamped.Direct.FindRef(Row.Bone, FVector::ZeroVector).Size());
			Row.bLimited |= FMath::RadiansToDegrees(Raw.Direct.FindRef(Row.Bone, FVector::ZeroVector).Size()) > Angle + 1.e-4;
			if (Angle > Row.Peak + 1.e-6 || (Angle > 0. && FMath::IsNearlyEqual(Angle, Row.Peak, 1.e-6) && Time < Row.PeakTime))
			{
				Row.Peak = Angle;
				Row.PeakTime = Time;
			}
		}
	};
	TSet<float> Delays;
	for (const auto& Link : Region.Links)
	{
		if (Link.Weight <= 0 || Source.GetBoneIndex(Link.Bone) == INDEX_NONE || Region.RecoveryTime <= 0) continue;
		if (Delays.Contains(Link.Delay)) continue;
		Delays.Add(Link.Delay);
		Duration = FMath::Max(Duration, double(Link.Delay) + Region.RecoveryTime);
		constexpr int32 Samples = 256;
		for (int32 Step = 0; Step < Samples; ++Step)
		{
			Measure(Link.Delay + double(Region.RecoveryTime) * Step / Samples);
		}
	}
	double Largest = 0.;
	for (const auto& Row : Readings)
	{
		if (Row.Peak > Largest)
		{
			Largest = Row.Peak;
			PeakTime = Row.PeakTime;
		}
	}
	if (Largest <= 0.) Warning = TEXT("当前无旋转，请检查冲击倍率、角度上限和骨骼权重");
}

void FWcBoneHitPreview::Seek(double Seconds, USkeletalMeshComponent& Source, UPoseableMeshComponent& Output)
{
	Position = FMath::Clamp(Seconds, 0., Duration);
	if (!Output.RequiredBones.IsValid()) return;
	FWcBoneHitRotations Rotations;
	Hit.SampleAtTime(Position, Limit, Rotations);
	FMemMark Mark(FMemStack::Get());
	FCompactPose Pose;
	Pose.SetBoneContainer(&Output.RequiredBones);
	const auto Base = Source.GetBoneSpaceTransformsView();
	if (Base.Num() != Output.BoneSpaceTransforms.Num() || Base.Num() != Pose.GetNumBones()) return;
	// UPoseableMeshComponent's RequiredBones contains every mesh bone in mesh order.
	for (const auto Bone : Pose.ForEachBoneIndex()) Pose[Bone] = Base[Bone.GetInt()];
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 1.f);
	for (const auto Bone : Pose.ForEachBoneIndex()) Output.BoneSpaceTransforms[Bone.GetInt()] = Pose[Bone];
	Output.RefreshBoneTransforms();

	for (auto& Row : Readings)
	{
		if (Row.bMissing) continue;
		const FVector Rotation = Rotations.Direct.FindRef(Row.Bone, FVector::ZeroVector);
		Row.Current = FMath::RadiansToDegrees(Rotation.Size());
		Row.bAtLimit = Row.bLimited && FMath::IsNearlyEqual(Row.Current, double(Limit), 1.e-4);
		if (const auto* Joint = Joints.Find(Row.Bone))
		{
			Row.SignedRadians = FVector::DotProduct(Rotation, Joint->Axis);
		}
		const int32 Bone = Source.GetBoneIndex(Row.Bone);
		const auto PoseDelta = [&](int32 Index)
		{
			return (Output.GetComponentSpaceTransforms()[Index].GetRotation() *
				Source.GetComponentSpaceTransforms()[Index].GetRotation().Inverse()).GetNormalized();
		};
		const int32 Parent = Source.GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(Bone);
		const auto& Original = Source.GetComponentSpaceTransforms();
		const auto& Result = Output.GetComponentSpaceTransforms();
		const FVector End = Result[Bone].GetLocation();
		Row.Displacement = FVector::Distance(Original[Bone].GetLocation(), End);
		if (Parent != INDEX_NONE)
		{
			// Keep earlier corrections. Only undo the translation applied at this joint.
			Row.ParentPoint = Result[Parent].GetLocation();
			Row.UncorrectedPoint = Result[Parent].TransformPosition(Base[Bone].GetTranslation());
			Row.CorrectionDistance = FVector::Distance(Row.UncorrectedPoint, End);
			Row.BaseLength = FVector::Distance(Original[Parent].GetLocation(), Original[Bone].GetLocation());
			Row.CurrentLength = FVector::Distance(Row.ParentPoint, End);
			Row.LengthChange = Row.CurrentLength - Row.BaseLength;
		}
		const FQuat ParentDelta = Parent == INDEX_NONE ? FQuat::Identity : PoseDelta(Parent);
		const FQuat Total = PoseDelta(Bone);
		const FQuat Own = Rotation.IsNearlyZero() ? FQuat::Identity : FQuat(Rotation.GetSafeNormal(), Rotation.Size());
		const FQuat Inherited = (Total * Own.Inverse()).GetNormalized();
		Row.Inherited = FMath::RadiansToDegrees(Inherited.AngularDistance(FQuat::Identity));
		Row.Compensation = FMath::RadiansToDegrees(ParentDelta.AngularDistance(Inherited));
		Row.InheritedPoseAngle = FMath::RadiansToDegrees(Total.AngularDistance(FQuat::Identity));
	}
}
