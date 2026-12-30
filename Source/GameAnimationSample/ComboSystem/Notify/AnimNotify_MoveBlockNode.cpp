// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimNotify_MoveBlockNode.h"

void UAnimNotify_MoveBlockNode::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
                                            float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	player = Cast<AWcPlayerCharacter>(MeshComp->GetOwner());
	if (player)
	{
		Handle =  player->GetInputManagerComp()->AddProcessInputDelegate(FProcessInputDelegate::FDelegate::CreateUObject(this,&UAnimNotify_MoveBlockNode::ProcessMoveInput));
	}
}

void UAnimNotify_MoveBlockNode::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	if (player)
	{
		player->GetInputManagerComp()->RemoveProcessInputDelegate(Handle);
	}
}

void UAnimNotify_MoveBlockNode::ProcessMoveInput(const FInputActionValue& Value, FGameplayTag InputTag,
	ETriggerEvent Event)
{
	if (InputTag == FGameplayTag::RequestGameplayTag("Input.Move")&& Event == ETriggerEvent::Triggered)
	{
		player->StopAnimMontage();
	}
}
