#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "DamageHitTypes.generated.h"

UENUM(BlueprintType)
enum class EHitImpact : uint8
{
	Light UMETA(DisplayName="轻"),
	Medium UMETA(DisplayName="中"),
	Heavy UMETA(DisplayName="重")
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FDamageHitContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	TObjectPtr<AActor> Attacker = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FHitResult Hit;

	// DT_HitEffect row. None keeps the inline damage and impact.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	FName HitEffectId = NAME_None;

	// Resolved before PrepareHit, which may adjust the values for this target.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	float BaseDamage = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	EHitImpact Impact = EHitImpact::Light;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	float DamageMultiplier = 1.f;
};
