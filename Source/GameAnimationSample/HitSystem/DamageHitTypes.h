#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "DamageHitTypes.generated.h"

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FDamageHitContext
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	TObjectPtr<AActor> Attacker = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Hit")
	FHitResult Hit;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	float BaseDamage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	float DamageMultiplier = 1.f;
};
