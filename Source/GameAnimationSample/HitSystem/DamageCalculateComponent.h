#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DamageHitTypes.h"
#include "DamageCalculateComponent.generated.h"

UCLASS(Blueprintable, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UDamageCalculateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Damage", meta=(ClampMin="0"))
	float Armor = 0.f;

	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category="Damage")
	float CalculateDamage(const FDamageHitContext& Context) const;

	// Only the target's hit processor commits damage.
private:
	friend class UDamageHitProcessComponent;
	float ResolveDamage(const FDamageHitContext& Context);
};
