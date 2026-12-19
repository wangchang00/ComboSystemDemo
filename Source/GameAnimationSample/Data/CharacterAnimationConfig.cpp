#include "CharacterAnimationConfig.h"
#include "Animation/AnimMontage.h"

UCharacterAnimationConfig::UCharacterAnimationConfig()
{
	HitReactionsByImpact.Add(EHitImpact::Light);
	HitReactionsByImpact.Add(EHitImpact::Medium);
	HitReactionsByImpact.Add(EHitImpact::Heavy);
}

void UCharacterAnimationConfig::PostLoad()
{
	Super::PostLoad();
	if (HitReactions.Front || HitReactions.Back || HitReactions.Left || HitReactions.Right)
	{
		HitReactionsByImpact.Add(EHitImpact::Light, HitReactions);
		HitReactions = FHitReactionAnimations();
	}
}
