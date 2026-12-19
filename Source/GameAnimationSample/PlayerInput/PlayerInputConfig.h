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

// Configuration only: runtime pre-input queue behavior will be implemented separately.
USTRUCT(BlueprintType)
struct FPreInputConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pre Input")
	FGameplayTag InputTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pre Input")
	TArray<ETriggerEvent> AcceptedEvents;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pre Input")
	float StorageTime = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pre Input")
	int32 Priority = 0;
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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pre Input")
	TArray<FPreInputConfig> PreInputConfigs;
};
