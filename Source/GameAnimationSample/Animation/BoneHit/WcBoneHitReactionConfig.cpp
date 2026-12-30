#include "WcBoneHitReactionConfig.h"

#include "Engine/SkeletalMesh.h"

int32 UWcBoneHitReactionConfig::FindRegion(const USkeletalMesh* Mesh, FName Bone) const
{
	if (!Mesh) return INDEX_NONE;
	const auto& Ref = Mesh->GetRefSkeleton();
	for (int32 Id = Ref.FindBoneIndex(Bone); Id != INDEX_NONE; Id = Ref.GetParentIndex(Id))
	{
		const FName Parent = Ref.GetBoneName(Id);
		const int32 Index = Regions.IndexOfByPredicate([Parent](const auto& R) { return R.HitBones.Contains(Parent); });
		if (Index != INDEX_NONE) return Index;
	}
	return INDEX_NONE;
}

UWcBoneHitReactionConfig::UWcBoneHitReactionConfig()
{
#if WITH_EDITORONLY_DATA
	PreviewMesh = FSoftObjectPath(TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	PreviewAnimation = FSoftObjectPath(TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Stand_Idle_Loop.M_Neutral_Stand_Idle_Loop"));
#endif

	ImpactScales = {{EHitImpact::Light, 0.65f}, {EHitImpact::Medium, 1.f}, {EHitImpact::Heavy, 1.35f}};

	Regions = {
		{{"head", "neck_02", "neck_01"},
		 {{"head", .4f}, {"neck_02", .25f}, {"neck_01", .2f, .008f}, {"spine_05", .15f, .016f}}, 16.f, .26f},
		{{"spine_05", "spine_04", "spine_03"},
		 {{"spine_04", .45f}, {"spine_03", .35f, .006f}, {"spine_02", .2f, .014f}}, 10.f, .32f},
		{{"spine_02", "spine_01", "pelvis"},
		 {{"spine_01", .65f}, {"spine_02", .35f, .01f}}, 8.f, .34f},
		{{"clavicle_l", "upperarm_l"}, {{"upperarm_l", .55f}, {"clavicle_l", .45f, .008f}}, 14.f, .25f},
		{{"clavicle_r", "upperarm_r"}, {{"upperarm_r", .55f}, {"clavicle_r", .45f, .008f}}, 14.f, .25f},
		{{"lowerarm_l"}, {{"lowerarm_l", .7f}, {"upperarm_l", .3f, .01f}}, 12.f, .22f},
		{{"lowerarm_r"}, {{"lowerarm_r", .7f}, {"upperarm_r", .3f, .01f}}, 12.f, .22f},
		{{"thigh_l"}, {{"thigh_l", 1.f}}, 5.f, .25f},
		{{"thigh_r"}, {{"thigh_r", 1.f}}, 5.f, .25f},
		{{"calf_l"}, {{"calf_l", .7f}, {"thigh_l", .3f, .01f}}, 6.f, .25f},
		{{"calf_r"}, {{"calf_r", .7f}, {"thigh_r", .3f, .01f}}, 6.f, .25f}
	};
}
