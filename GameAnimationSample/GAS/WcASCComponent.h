// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"

#include "WcASCComponent.generated.h"


UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UWcAscComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UWcAscComponent();

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Ability")
	FGameplayAbilitySpecHandle GiveWcAbility(TSubclassOf<UGameplayAbility> AbilityClass, int32 AbilityLevel = 1, int32 InputID = -1, UObject* SourceObject = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Ability")
	bool ActiveAbility(TSubclassOf<UGameplayAbility> AbilityClass, bool bAllowRemoteActivation = true);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Ability")
	bool HasWcAbility(TSubclassOf<UGameplayAbility> AbilityClass) const;

	UFUNCTION(BlueprintCallable, Category = "Ability")
	bool RemoveWcAbilityByHandle(FGameplayAbilitySpecHandle AbilityHandle);

	UFUNCTION(BlueprintCallable, Category = "Ability")
	int32 RemoveWcAbilityByClass(TSubclassOf<UGameplayAbility> AbilityClass);

};
