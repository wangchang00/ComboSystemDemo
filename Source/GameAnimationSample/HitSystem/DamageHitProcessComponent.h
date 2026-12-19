#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DamageHitTypes.h"
#include "DamageHitProcessComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDamageHitReaction, const FDamageHitContext&, Context);

UCLASS(Blueprintable, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UDamageHitProcessComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	bool bInvulnerable = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	bool bBlocking = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit", meta=(ClampMin="0", ClampMax="1"))
	float BlockMultiplier = 0.25f;

	// Return false to reject the hit. Changes to Context reach the calculator.
	UFUNCTION(BlueprintNativeEvent, Category="Hit")
	bool PrepareHit(UPARAM(ref) FDamageHitContext& Context);

	UPROPERTY(BlueprintAssignable, Category="Hit")
	FOnDamageHitReaction OnHitReaction;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Hit")
	float ProcessHit(FDamageHitContext Context);
};
