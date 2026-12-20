#pragma once

#include "WcGameplayAbility.h"
#include "WcGameplayAbility_PlayMontage.generated.h"

/** 激活时播放指定蒙太奇，播放完成或中断时结束技能。 */
UCLASS(Blueprintable)
class GAMEANIMATIONSAMPLE_API UWcGameplayAbility_PlayMontage : public UWcGameplayAbility
{
	GENERATED_BODY()

public:
	UWcGameplayAbility_PlayMontage();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Montage")
	TObjectPtr<UAnimMontage> MontageToPlay = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Montage", meta = (ClampMin = "0.01"))
	float PlayRate = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Montage")
	FName StartSection = NAME_None;

#if WITH_EDITOR
	virtual void PostLoad() override;
	virtual void PostCDOCompiled(const FPostCDOCompiledContext& Context) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual bool CanEditChange(const FProperty* InProperty) const override;
#endif

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

private:
	UFUNCTION()
	void HandleMontageCompleted();

	UFUNCTION()
	void HandleMontageInterrupted();
};
