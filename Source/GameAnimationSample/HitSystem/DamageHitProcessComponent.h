#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DamageHitTypes.h"
#include "DamageHitProcessComponent.generated.h"

class AWcCharacter;
struct FHitEffectTableRow;

UENUM(BlueprintType)
enum class EHitReactionDirection : uint8
{
	Front, Back, Left, Right
};

enum class EHitOutcome : uint8
{
	Invulnerable, SelfHit, InvalidTarget, MissingEffect, MissingCalculator, Rejected, Resolved
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDamageHitReaction, const FDamageHitContext&, InContext);

UCLASS(Blueprintable, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UDamageHitProcessComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDamageHitProcessComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Hit")
	bool bInvulnerable = false;

	// Return false to reject the hit. Changes to Context reach the calculator.
	UFUNCTION(BlueprintNativeEvent, Category="Hit")
	bool PrepareHit(UPARAM(ref) FDamageHitContext& Context);

	UPROPERTY(BlueprintAssignable, Category="Hit")
	FOnDamageHitReaction OnHitReaction;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Hit")
	float ProcessHit(FDamageHitContext Context);

	UFUNCTION(BlueprintPure, Category="Hit")
	EHitReactionDirection GetHitDirection(const FDamageHitContext& Context) const;

	// 仅播放本地表现，不重复结算伤害。
	void PlayHitEffects(const FHitEffectTableRow& Effect, const FTransform& ImpactTransform) const;

private:
	struct FResolution
	{
		EHitOutcome Outcome;
		float Applied = 0.f;
		TOptional<EHitReactionDirection> Direction = {};
	};
	FResolution ResolveHit(AActor* Target, FDamageHitContext& Context);
	bool ResolveHitEffect(FDamageHitContext& Context, FHitEffectTableRow& Effect) const;
	void ApplyHitTimeDilation(const FHitEffectTableRow& Effect, AActor* Attacker) const;
	void ApplyBackForce(const FHitEffectTableRow& Effect, const FVector& Direction);
	void PlayHitReaction(const AWcCharacter& Character, EHitReactionDirection Direction, EHitImpact Impact);

	UPROPERTY(Transient)
	TObjectPtr<class UPlayMontageCallbackProxy> HitMontageProxy;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayHitEffects(FName HitEffectId, FVector_NetQuantize10 ImpactPoint, FVector_NetQuantizeNormal ImpactNormal);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayHitReaction(EHitReactionDirection Direction, EHitImpact Impact);
};
