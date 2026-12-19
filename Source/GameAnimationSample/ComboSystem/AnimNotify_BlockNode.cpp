// Fill out your copyright notice in the Description page of Project Settings.


#include "AnimNotify_BlockNode.h"

#include "GameAnimationSample/Character/WcPlayerCharacter.h"

void UAnimNotify_BlockNode::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
                                        float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);

	AWcPlayerCharacter* CombOwner =	Cast<AWcPlayerCharacter>(MeshComp->GetOwner());
	if (CombOwner)
	{
		for (auto input: InputTags)
		{
			CombOwner->GetComboSystemComponent()->AddNodeBlockInput(input);
		}
		if (CombOwner->InputManagerComp)
		{
			FStoredPreInput PreInput  = FStoredPreInput();
			CombOwner->GetInputManagerComp()->GetBestPreInput(PreInput);
			if (InputTags.HasTag(PreInput.InputTag))
			{
				// TODO: 应用预输入
				CombOwner->GetInputManagerComp()->InjectInput(PreInput.InputTag,PreInput.InputEvent,PreInput.InputValue,false);
			}
		}
	}
}

void UAnimNotify_BlockNode::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyEnd(MeshComp, Animation, EventReference);
	
	AWcPlayerCharacter* CombOwner =	Cast<AWcPlayerCharacter>(MeshComp->GetOwner());
	if (CombOwner)
	{
		for (auto input: InputTags)
		{
			CombOwner->GetComboSystemComponent()->RemoveNodeBlockInput(input);
		}
	}
}
