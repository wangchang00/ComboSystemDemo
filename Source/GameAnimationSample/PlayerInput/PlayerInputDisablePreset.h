// Input disable preset asset.
#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "EnhancedInputComponent.h"
#include "Engine/DataAsset.h"
#include "PlayerInputDisablePreset.generated.h"

USTRUCT(BlueprintType)
struct FInputDisableEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	FGameplayTag InputTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	ETriggerEvent InputEvent = ETriggerEvent::Triggered;
};

UCLASS(BlueprintType)
class GAMEANIMATIONSAMPLE_API UPlayerInputDisablePreset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	TArray<FInputDisableEntry> InputDisables;
};
