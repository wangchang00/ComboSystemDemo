// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WcGameplayAbility.generated.h"

class UAnimMontage;

/**
 * 
 */
UCLASS()
class GAMEANIMATIONSAMPLE_API UWcGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

#if WITH_EDITORONLY_DATA
public:
	/** 仅用于技能编辑器预览，不影响技能运行时播放的蒙太奇。 */
	UPROPERTY(EditDefaultsOnly, Category = "Skill|Preview")
	TObjectPtr<UAnimMontage> PreviewMontage = nullptr;
#endif
};
