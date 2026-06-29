// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ComboNodeConditionBase.generated.h"

class AWcPlayerCharacter;

/**
 * 
 */
UCLASS(EditInlineNew,Blueprintable)
class GAMEANIMATIONSAMPLE_API UComboNodeConditionBase : public UObject
{
	GENERATED_BODY()
public:
	virtual bool CheckCondition(AWcPlayerCharacter* Owner);
	virtual FString GetConditionDebugDisplayName();
};
