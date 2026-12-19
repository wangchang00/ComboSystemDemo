#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DamageHitTypes.h"
#include "DamageHitProcessComponent.generated.h"

UENUM(BlueprintType)
enum class EHitReactionDirection : uint8
{
	Front, Back, Left, Right
};

enum class EHitOutcome : uint8
{
	Invulnerable, SelfHit, InvalidTarget, MissingEffect, MissingCalculator, Rejected, Resolved
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDamageHitReaction, const FDamageHitContext&, Context);

UCLASS(Blueprintable, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UDamageHitProcessComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDamageHitProcessComponent();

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

	UFUNCTION(BlueprintPure, Category="Hit")
	EHitReactionDirection GetHitDirection(const FDamageHitContext& Context) const;

private:
	struct FResolution
	{
		EHitOutcome Outcome;
		float Applied = 0.f;
		TOptional<EHitReactionDirection> Direction = {};
	};
	FResolution ResolveHit(AActor* Target, FDamageHitContext& Context);

	UPROPERTY(Transient)
	TObjectPtr<class UPlayMontageCallbackProxy> HitMontageProxy;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayHitReaction(EHitReactionDirection Direction, EHitImpact Impact);
};
