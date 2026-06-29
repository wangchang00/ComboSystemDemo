// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "InputAction.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Engine/DataAsset.h"
#include "PlayerInputConfig.generated.h"

/**
 * 
 */
USTRUCT(Blueprintable)
struct FInputMappingData
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	UInputAction* InputAction;
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	FGameplayTag InputTagData;
};
UCLASS()
class GAMEANIMATIONSAMPLE_API UPlayerInputConfig : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	UInputMappingContext* IMC;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FInputMappingData> InputDataMappings;
};
