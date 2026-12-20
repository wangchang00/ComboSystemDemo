#include "WcGameplayAbility_PlayMontage.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Animation/AnimMontage.h"

UWcGameplayAbility_PlayMontage::UWcGameplayAbility_PlayMontage()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	bRetriggerInstancedAbility = true;
}

void UWcGameplayAbility_PlayMontage::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!IsValid(MontageToPlay) || PlayRate <= 0.f ||
		(!StartSection.IsNone() && MontageToPlay->GetSectionIndex(StartSection) == INDEX_NONE) ||
		!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// 混出期间也接收中断通知，避免被下一个技能覆盖后收不到完成回调。
	UAbilityTask_PlayMontageAndWait* Task = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(
		this, NAME_None, MontageToPlay, PlayRate, StartSection, true, 1.f, 0.f, /*bAllowInterruptAfterBlendOut=*/true);
	if (!Task)
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Task->OnCompleted.AddDynamic(this, &ThisClass::HandleMontageCompleted);
	Task->OnInterrupted.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	Task->OnCancelled.AddDynamic(this, &ThisClass::HandleMontageInterrupted);
	Task->ReadyForActivation();
}

void UWcGameplayAbility_PlayMontage::HandleMontageCompleted()
{
	if (IsActive() && !bIsAbilityEnding)
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, false);
	}
}

void UWcGameplayAbility_PlayMontage::HandleMontageInterrupted()
{
	if (IsActive() && !bIsAbilityEnding)
	{
		EndAbility(GetCurrentAbilitySpecHandle(), GetCurrentActorInfo(), GetCurrentActivationInfo(), true, true);
	}
}

#if WITH_EDITOR
void UWcGameplayAbility_PlayMontage::PostLoad()
{
	Super::PostLoad();
	PreviewMontage = MontageToPlay;
}

void UWcGameplayAbility_PlayMontage::PostCDOCompiled(const FPostCDOCompiledContext& Context)
{
	Super::PostCDOCompiled(Context);
	PreviewMontage = MontageToPlay;
}

void UWcGameplayAbility_PlayMontage::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	PreviewMontage = MontageToPlay;
	Super::PostEditChangeProperty(PropertyChangedEvent);
}

bool UWcGameplayAbility_PlayMontage::CanEditChange(const FProperty* InProperty) const
{
	return InProperty && InProperty->GetFName() != GET_MEMBER_NAME_CHECKED(UWcGameplayAbility, PreviewMontage)
		&& Super::CanEditChange(InProperty);
}
#endif
