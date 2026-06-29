// Fill out your copyright notice in the Description page of Project Settings.


#include "WcASCComponent.h"


// Sets default values for this component's properties
UWcAscComponent::UWcAscComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}
// Called when the game starts
void UWcAscComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


// Called every frame
void UWcAscComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

FGameplayAbilitySpecHandle UWcAscComponent::GiveWcAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 AbilityLevel, int32 InputID, UObject* SourceObject)
{
	if (!AbilityClass)
	{
		return FGameplayAbilitySpecHandle();
	}

	const int32 SafeAbilityLevel = FMath::Max(1, AbilityLevel);
	FGameplayAbilitySpec AbilitySpec(AbilityClass, SafeAbilityLevel, InputID, SourceObject);
	return GiveAbility(AbilitySpec);
}

bool UWcAscComponent::ActiveAbility(TSubclassOf<UGameplayAbility> AbilityClass, bool bAllowRemoteActivation)
{
	if (!AbilityClass)
	{
		return false;
	}

	return TryActivateAbilityByClass(AbilityClass, bAllowRemoteActivation);
}

bool UWcAscComponent::HasWcAbility(TSubclassOf<UGameplayAbility> AbilityClass) const
{
	if (!AbilityClass)
	{
		return false;
	}

	for (const FGameplayAbilitySpec& AbilitySpec : GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetClass() == AbilityClass)
		{
			return true;
		}
	}

	return false;
}

bool UWcAscComponent::RemoveWcAbilityByHandle(FGameplayAbilitySpecHandle AbilityHandle)
{
	if (!AbilityHandle.IsValid() || !FindAbilitySpecFromHandle(AbilityHandle))
	{
		return false;
	}

	ClearAbility(AbilityHandle);
	return true;
}

int32 UWcAscComponent::RemoveWcAbilityByClass(TSubclassOf<UGameplayAbility> AbilityClass)
{
	if (!AbilityClass)
	{
		return 0;
	}

	TArray<FGameplayAbilitySpecHandle> AbilityHandlesToRemove;
	for (const FGameplayAbilitySpec& AbilitySpec : GetActivatableAbilities())
	{
		if (AbilitySpec.Ability && AbilitySpec.Ability->GetClass() == AbilityClass)
		{
			AbilityHandlesToRemove.Add(AbilitySpec.Handle);
		}
	}

	for (const FGameplayAbilitySpecHandle& AbilityHandle : AbilityHandlesToRemove)
	{
		ClearAbility(AbilityHandle);
	}

	return AbilityHandlesToRemove.Num();
}

