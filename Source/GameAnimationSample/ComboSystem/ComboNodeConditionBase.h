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
	/** 自动流转会每帧检查。只读取角色状态，不在条件中切换技能。 */
	UFUNCTION(BlueprintNativeEvent, Category="ComboSystem")
	bool CheckCondition(AWcPlayerCharacter* Owner);
	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner);
	virtual FString GetConditionDebugDisplayName();
};
