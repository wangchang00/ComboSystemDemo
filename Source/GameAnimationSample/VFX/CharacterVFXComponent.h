#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterVFXComponent.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;

/** Local cosmetic effects. A non-empty ID identifies one replaceable effect per owner. */
UCLASS(ClassGroup=(VFX), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UCharacterVFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCharacterVFXComponent();

	/** Follow a mesh socket or bone. Leave EffectId empty to allow overlapping instances.
	 * Duration <= 0 lets the system finish naturally or run until explicitly stopped. */
	UFUNCTION(BlueprintCallable, Category="VFX", meta=(AutoCreateRefTerm="RelativeTransform", AdvancedDisplay="RelativeTransform,Duration"))
	UNiagaraComponent* PlayAttachedEffect(UNiagaraSystem* System, const FTransform& RelativeTransform,
		FName EffectId = NAME_None, FName SocketName = NAME_None, float Duration = 0.f);

	/** Spawn at a fixed world transform, e.g. the impact point of a hit. */
	UFUNCTION(BlueprintCallable, Category="VFX", meta=(AdvancedDisplay="EffectId,Duration"))
	UNiagaraComponent* PlayEffectAtLocation(UNiagaraSystem* System, const FTransform& WorldTransform,
		FName EffectId = NAME_None, float Duration = 0.f);

	UFUNCTION(BlueprintPure, Category="VFX")
	UNiagaraComponent* FindEffect(FName EffectId) const;

	UFUNCTION(BlueprintCallable, Category="VFX")
	bool StopEffect(FName EffectId);

	UFUNCTION(BlueprintCallable, Category="VFX")
	bool StopEffectInstance(UNiagaraComponent* Instance);

	UFUNCTION(BlueprintCallable, Category="VFX")
	void StopAllEffects();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FActiveEffect
	{
		FName Id;
		TWeakObjectPtr<UNiagaraComponent> Instance;
		FTimerHandle Timer;
	};

	TArray<FActiveEffect> ActiveEffects;

	UNiagaraComponent* StartEffect(UNiagaraComponent* Instance, FName EffectId, float Duration);
	void RemoveEffectAt(int32 Index, bool bDestroy);

	UFUNCTION()
	void OnEffectFinished(UNiagaraComponent* Instance);
};
