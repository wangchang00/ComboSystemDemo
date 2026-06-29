// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboNodeConditionBase.h"

#include "GameAnimationSample/Character/WcPlayerCharacter.h"

bool UComboNodeConditionBase::CheckCondition(AWcPlayerCharacter* Owner)
{
	return true;
}

FString UComboNodeConditionBase::GetConditionDebugDisplayName()
{
	return FString::Printf(TEXT("无效条件"));
}
