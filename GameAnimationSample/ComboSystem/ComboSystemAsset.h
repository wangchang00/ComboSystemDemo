// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ComboSystemDefinition.h"
#include "Engine/DataAsset.h"
#include "ComboSystemAsset.generated.h"

class UEdGraph;

UCLASS(BlueprintType)
class GAMEANIMATIONSAMPLE_API UComboSystemAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combo")
	TArray<FComboNodeInfoData> ComboNodes;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UEdGraph> ComboGraph;
#endif
};
