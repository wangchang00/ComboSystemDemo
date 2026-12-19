#pragma once

#if WITH_EDITOR
#include "CoreMinimal.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"

class UAnimMontage;
struct FHitReactionAnimations;

// An observer may return a per-call completion callback. Nested hits never share state.
struct GAMEANIMATIONSAMPLE_API FHitObservation
{
	using FCompletion = TFunction<void(EHitOutcome, float, TOptional<EHitReactionDirection>)>;
	DECLARE_DELEGATE_RetVal_TwoParams(FCompletion, FBegin, const UDamageHitProcessComponent&, const FDamageHitContext&);
	DECLARE_DELEGATE_FourParams(FReaction, const UDamageHitProcessComponent&, const FHitReactionAnimations*, UAnimMontage*, bool);
	static FBegin Begin;
	static FReaction Reaction;
};
#endif
