#include "SWcSkillViewport.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	bool HasMotion(const UAnimMontage* Asset)
	{
		return Asset && !Asset->SlotAnimTracks.IsEmpty() &&
			Asset->SlotAnimTracks[0].AnimTrack.AnimSegments.ContainsByPredicate([](const FAnimSegment& Segment)
			{
				const auto* Anim = Segment.GetAnimReference().Get();
				return Segment.IsValid() && Anim && Anim->HasRootMotion();
			});
	}

	FTransform MotionDelta(const UAnimMontage* Asset, float From, float To)
	{
		To = FMath::Min(To, Asset->GetPlayLength());
		if (To <= From) return FTransform::Identity;
		FTransform Delta = Asset->ExtractRootMotionFromTrackRange(From, To, FAnimExtractContext(double(To), true));
		Delta.SetScale3D(FVector::OneVector);
		return Delta;
	}
}

bool SWcSkillViewport::UpdateTransitionParams(FWcTransitionPreview& Pair) const
{
	const auto* Target = Pair.Target.Get();
	const FName Section = Pair.TargetSection;
	if (!CanPlay() || !IsValid(Target) || Target->SlotAnimTracks.IsEmpty() || !Target->GetSkeleton() ||
		!Target->GetSkeleton()->IsCompatibleMesh(Mesh->GetSkeletalMeshAsset())) return false;
	const int32 Index = Section.IsNone() ? INDEX_NONE : Target->GetSectionIndex(Section);
	if (!Section.IsNone() && Index == INDEX_NONE) return false;
	const float Start = Index == INDEX_NONE ? 0.f : Target->CompositeSections[Index].GetTime();
	const float TargetRate = Pair.TargetPlayRate * Target->RateScale;
	if (!(EffectiveRate() > 0.f && TargetRate > 0.f && Duration() > ClipStart && Target->GetPlayLength() > Start)) return false;
	Pair.SourceRate = EffectiveRate();
	Pair.TargetRate = TargetRate;
	Pair.TargetStart = Start;
	Pair.SourceLength = (Duration() - ClipStart) / Pair.SourceRate;
	Pair.TargetLength = (Target->GetPlayLength() - Start) / TargetRate;
	Pair.Cut = FMath::Clamp(Pair.Cut, 0.f, Pair.SourceLength);
	Pair.Blend = FMath::Clamp(Pair.Blend, 0.f, FMath::Min(Pair.SourceLength - Pair.Cut, Pair.TargetLength));
	return true;
}

bool SWcSkillViewport::BeginTransition(UAnimMontage* Target, float Rate, FName Section, float Cut, float Blend, bool bLoopPreview)
{
	EndTransition();
	auto Preview = MakeUnique<FWcTransitionPreview>();
	Preview->Target = Target;
	Preview->TargetSection = Section;
	Preview->TargetPlayRate = Rate;
	if (!UpdateTransitionParams(*Preview)) return false;

	// 在同一预览网格上采样，保证双方的骨骼索引和参考姿势一致。
	TargetMesh = NewObject<USkeletalMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	TargetMesh->SetVisibility(false);
	TargetMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	TargetMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Scene.AddComponent(TargetMesh, FTransform::Identity);
	TargetMesh->SetSkeletalMesh(Mesh->GetSkeletalMeshAsset());
	TargetMesh->SetAnimation(Target);
	auto* Instance = TargetMesh->GetSingleNodeInstance();
	if (!Instance || Instance->GetAnimationAsset() != Target)
	{
		Scene.RemoveComponent(TargetMesh);
		TargetMesh = nullptr;
		return false;
	}
	Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	Mesh->SetComponentSpaceTransformsDoubleBuffering(false);
	Transition = MoveTemp(Preview);
	auto& Pair = *Transition;
	Pair.bLoop = bLoopPreview;
	SetTransitionTiming(Cut < 0.f ? Pair.SourceLength * 0.7f : Cut, Blend);
	SeekTransition(Pair.Begin(), true);
	return true;
}

void SWcSkillViewport::EndTransition()
{
	if (!Transition) return;
	Transition.Reset();
	Scene.RemoveComponent(TargetMesh);
	TargetMesh = nullptr;
	Mesh->SetComponentSpaceTransformsDoubleBuffering(true);
	RefreshRootMotion();
	ScrubTo(Position);
}

void SWcSkillViewport::SetTransitionTiming(float Cut, float Blend)
{
	if (!Transition || !Transition->Target.IsValid() || !CanPlay()) return;
	auto& Pair = *Transition;
	Pair.Cut = FMath::Clamp(Cut, 0.f, Pair.SourceLength);
	Pair.Blend = FMath::Clamp(Blend, 0.f, FMath::Min(Pair.SourceLength - Pair.Cut, Pair.TargetLength));
	RefreshTransitionMotion();
	SeekTransition(Pair.Cut + Pair.Blend * 0.5f, false);
}

void SWcSkillViewport::RefreshTransitionMotion()
{
	auto& Pair = *Transition;
	const auto* A = LoadedMontage.Get();
	const auto* B = Pair.Target.Get();
	Pair.bSourceRoot = HasMotion(A);
	Pair.bTargetRoot = HasMotion(B);
	bHasRootMotion = Pair.bSourceRoot || Pair.bTargetRoot;
	bMotionDirty = false;
	Trajectory.Reset();
	PathLength = 0;
	Pair.Motion.Reset();
	if (!bHasRootMotion || !A || !B) return;

	// 只缓存重叠段，在局部坐标内按权重累加根运动增量。任意拖动或循环都从相同起点求值。
	const float SourceCut = ClipStart + Pair.Cut * Pair.SourceRate;
	FTransform Root = Pair.bSourceRoot ? MotionDelta(A, ClipStart, SourceCut) * ClipOrigin : ClipOrigin;
	Pair.Motion.Add(Root);
	const int32 Count = FMath::Clamp(FMath::CeilToInt(Pair.Blend * 120.f), 0, 1200);
	for (int32 i = 0; i < Count; ++i)
	{
		const float From = Pair.Blend * i / Count;
		const float To = Pair.Blend * (i + 1) / Count;
		const auto DA = Pair.bSourceRoot ? MotionDelta(A, SourceCut + From * Pair.SourceRate, SourceCut + To * Pair.SourceRate) : FTransform::Identity;
		const auto DB = Pair.bTargetRoot ? MotionDelta(B, Pair.TargetStart + From * Pair.TargetRate, Pair.TargetStart + To * Pair.TargetRate) : FTransform::Identity;
		FTransform Step;
		Step.Blend(DA, DB, Pair.Alpha(Pair.Cut + (From + To) * 0.5f));
		Root = Step * Root;
		Pair.Motion.Add(Root);
	}
	if (!bShowTrajectory) return;
	const int32 Samples = FMath::Clamp(FMath::CeilToInt(Pair.Total() * 60.f), 1, 1200);
	for (int32 i = 0; i <= Samples; ++i)
	{
		const FVector P = TransitionMotionAt(Pair.Total() * i / Samples).GetLocation();
		if (i) PathLength += FVector::Distance(Trajectory.Last(), P);
		Trajectory.Add(P);
	}
}

FTransform SWcSkillViewport::TransitionMotionAt(float Time) const
{
	const auto& Pair = *Transition;
	if (Pair.Motion.IsEmpty()) return ClipOrigin;
	if (Time < Pair.Cut)
		return Pair.bSourceRoot ? MotionDelta(LoadedMontage.Get(), ClipStart, ClipStart + Time * Pair.SourceRate) * ClipOrigin : ClipOrigin;
	const float Elapsed = Time - Pair.Cut;
	if (Elapsed >= Pair.Blend)
		return Pair.bTargetRoot ? MotionDelta(Pair.Target.Get(), Pair.TargetStart + Pair.Blend * Pair.TargetRate,
			Pair.TargetStart + Elapsed * Pair.TargetRate) * Pair.Motion.Last() : Pair.Motion.Last();
	const float Index = Elapsed / Pair.Blend * (Pair.Motion.Num() - 1);
	const int32 Left = FMath::FloorToInt(Index);
	FTransform Result;
	Result.Blend(Pair.Motion[Left], Pair.Motion[FMath::Min(Left + 1, Pair.Motion.Num() - 1)], Index - Left);
	return Result;
}

void SWcSkillViewport::SeekTransition(float Time, bool bPlay)
{
	if (!Transition || !CanPlay() || !Transition->Target.IsValid()) return;
	auto& Pair = *Transition;
	Pair.Time = FMath::Clamp(Time, 0.f, Pair.Total());
	bPlaying = bPlay;
	Seek(ClipStart + FMath::Min(Pair.Time, Pair.Cut + Pair.Blend) * Pair.SourceRate);
}

void SWcSkillViewport::SampleTransition()
{
	const auto& Pair = *Transition;
	const float Weight = Pair.Alpha(Pair.Time);
	if (Weight <= 0.f || !Pair.Target.IsValid()) return;
	TargetMesh->GetSingleNodeInstance()->SetPosition(Pair.TargetStart + (Pair.Time - Pair.Cut) * Pair.TargetRate, false);
	TargetMesh->TickAnimation(0.f, false);
	TargetMesh->RefreshBoneTransforms();
	const auto From = Mesh->GetBoneSpaceTransformsView();
	const auto To = TargetMesh->GetBoneSpaceTransformsView();
	auto& Pose = Mesh->GetEditableComponentSpaceTransforms();
	const auto& Skeleton = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	if (From.Num() != To.Num() || From.Num() != Pose.Num() || Pose.Num() != Skeleton.GetNum()) return;
	// 父骨骼先于子骨骼。先混合局部姿势再沿层级重建，避免直接插值关节世界位置造成肢体缩短。
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		FTransform Local;
		Local.Blend(From[Bone], To[Bone], Weight);
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		Pose[Bone] = Parent == INDEX_NONE ? Local : Local * Pose[Parent];
		Pose[Bone].NormalizeRotation();
	}
}
