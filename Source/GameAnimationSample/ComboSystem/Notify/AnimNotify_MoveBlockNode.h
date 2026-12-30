// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "AnimNotify_MoveBlockNode.generated.h"

/**
 * 
 */
UCLASS(DisplayName = "移动打断窗口")
class GAMEANIMATIONSAMPLE_API UAnimNotify_MoveBlockNode : public UAnimNotifyState
{
	GENERATED_BODY()
	
public:
	virtual void NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	
	UFUNCTION()
	void ProcessMoveInput(const FInputActionValue& Value, FGameplayTag InputTag,ETriggerEvent Event);
	
	UPROPERTY()
	AWcPlayerCharacter* player;
	FDelegateHandle Handle;
};

