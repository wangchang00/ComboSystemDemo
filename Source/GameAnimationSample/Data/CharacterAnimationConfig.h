#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"
#include "CharacterAnimationConfig.generated.h"

class UAnimMontage;

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FHitReactionAnimations
{
	GENERATED_BODY()

	// Directions describe where the attack comes from in character space.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TObjectPtr<UAnimMontage> Front;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TObjectPtr<UAnimMontage> Back;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TObjectPtr<UAnimMontage> Left;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit")
	TObjectPtr<UAnimMontage> Right;
};

UCLASS(BlueprintType)
class GAMEANIMATIONSAMPLE_API UCharacterAnimationConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UCharacterAnimationConfig();
	virtual void PostLoad() override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Animation")
	TMap<EHitImpact, FHitReactionAnimations> HitReactionsByImpact;

private:
	// Keep the original property name so existing assets can migrate their four montages.
	UPROPERTY()
	FHitReactionAnimations HitReactions;
};
