// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboNodeConditionBase.h"

#include "GameAnimationSample/Character/WcPlayerCharacter.h"

bool UComboNodeConditionBase::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	return true;
}

FString UComboNodeConditionBase::GetConditionDebugDisplayName()
{
#if WITH_EDITORONLY_DATA
	return GetClass()->GetDisplayNameText().ToString();
#else
	return GetClass()->GetName();
#endif
}
