#include "AnimNode_WcBoneHitReaction.h"

#include "Animation/AnimInstance.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/HitSystem/WcBoneHitReactionComponent.h"

void FAnimNode_WcBoneHitReaction::PreUpdate(const UAnimInstance* InAnimInstance)
{
	const auto* Character = Cast<AWcCharacter>(InAnimInstance->GetOwningActor());
	if (IsValid(Character) && Character->GetMesh() == InAnimInstance->GetSkelMeshComponent()
		&& IsValid(Character->BoneHitReactionComponent))
	{
		Character->BoneHitReactionComponent->GetPoseSnapshot(Snapshot);
	}
	else
	{
		Snapshot.Reset();
	}
}

void FAnimNode_WcBoneHitReaction::Initialize_AnyThread(const FAnimationInitializeContext& Context)
{
	FAnimNode_Base::Initialize_AnyThread(Context);
	Source.Initialize(Context);
}

void FAnimNode_WcBoneHitReaction::CacheBones_AnyThread(const FAnimationCacheBonesContext& Context)
{
	Source.CacheBones(Context);
}

void FAnimNode_WcBoneHitReaction::Update_AnyThread(const FAnimationUpdateContext& Context)
{
	GetEvaluateGraphExposedInputs().Execute(Context);
	Source.Update(Context);
}

void FAnimNode_WcBoneHitReaction::Evaluate_AnyThread(FPoseContext& Output)
{
	Source.Evaluate(Output);
	FWcBoneHitReactionCaculate::ApplyToPose(Output.Pose, Snapshot, Alpha);
}

void FAnimNode_WcBoneHitReaction::GatherDebugData(FNodeDebugData& DebugData)
{
	DebugData.AddDebugItem(DebugData.GetNodeName(this));
	Source.GatherDebugData(DebugData);
}
