// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemComponent.h"

#include "GameAnimationSample/Character/WcPlayerCharacter.h"


// Sets default values for this component's properties
UComboSystemComponent::UComboSystemComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


FComboNodeInfoRunTimeData UComboSystemComponent::GetCurrentActiveComboNode()
{
	if (CurrentComboNodeInfoRunTimeData.IsValid())
	{
		return *CurrentComboNodeInfoRunTimeData.Get();
	}
	return FComboNodeInfoRunTimeData();
}

TSharedPtr<FComboNodeInfoRunTimeData> UComboSystemComponent::GetCurrentActiveComboNodePtr()
{
	return CurrentComboNodeInfoRunTimeData;
}

FComboNodeTransition UComboSystemComponent::GetCurrentNextTransitionFromInput(FGameplayTag InputTag)
{
	AWcPlayerCharacter* Owner = Cast<AWcPlayerCharacter>(GetOwner());
	if (!Owner)
		return FComboNodeTransition::InvalidTransition();
	
	if (!CurrentComboNodeInfoRunTimeData.IsValid())
		return FComboNodeTransition::InvalidTransition();
	
	TArray<FComboNodeTransition> ResTransitions = CheckNodeTransitionsFromInput(CurrentComboNodeInfoRunTimeData, InputTag);
	// Get Max priority
	if (!ResTransitions.IsEmpty())
	{
		return GetMaxPriorityTransition(ResTransitions);
	}
	else // Use Root Node
	{
		ResTransitions = CheckNodeTransitionsFromInput(RootComboNode, InputTag);
		if (!ResTransitions.IsEmpty())
			return GetMaxPriorityTransition(ResTransitions);
	}
	
	return FComboNodeTransition::InvalidTransition();
}

TArray<FComboNodeTransition>  UComboSystemComponent::CheckNodeTransitionsFromInput(TSharedPtr<FComboNodeInfoRunTimeData> Node,FGameplayTag inputTag)
{
	AWcPlayerCharacter* Owner = Cast<AWcPlayerCharacter>(GetOwner());
	TArray<FComboNodeTransition> ResTransitions;
	if (!Owner || !Node.IsValid())
	{
		return ResTransitions;
	}

	for (FComboNodeTransition transi : Node->StaticData.Transitions)
	{
		if (transi.Type == EComboTransitionType::InputTrans && transi.InputTag == inputTag)
		{
			bool conditionRes = true;
			if (!transi.TargetSlotPtr.IsValid() || transi.TargetSlotPtr->StaticData.AbilityClass == nullptr)
			{
				conditionRes = false;
			}

			for (UComboNodeConditionBase* cond : transi.Conditions)
			{
				if (cond && !cond->CheckCondition(Owner))
				{
					conditionRes = false;
				}
			}
			if (conditionRes)
			{
				ResTransitions.Add(transi);
			}
		}
	}
	return ResTransitions;
}

FComboNodeTransition UComboSystemComponent::GetMaxPriorityTransition(TArray<FComboNodeTransition> Transitions)
{
	int32 MaxPriority = MIN_int32;
	FComboNodeTransition finalTransition = FComboNodeTransition();
	if (!Transitions.IsEmpty())
	{
		for (auto transi : Transitions)
		{
			if (transi.Priority > MaxPriority)
			{
				MaxPriority = transi.Priority;
				finalTransition = transi;
			}
		}
		return finalTransition;
	}
	return FComboNodeTransition::InvalidTransition();
}

// Called when the game starts
void UComboSystemComponent::BeginPlay()
{
	Super::BeginPlay();
	// ...
	InitRunTimeDataFromAsset(ComboAsset);
	
	AWcPlayerCharacter* PlayerCharacter = Cast<AWcPlayerCharacter>(GetOwner());
	if (!PlayerCharacter)
		return;
	PlayerCharacter->GetInputManagerComp()->AddProcessInputDelegate(FProcessInputDelegate::FDelegate::CreateUObject(this,&UComboSystemComponent::ProcessComboSwitchFromInput));
	PlayerCharacter->GetASCComponent()->OnAbilityEnded.AddUObject(this,&UComboSystemComponent::ProcessOnNodeAbilityEnded);
}

void UComboSystemComponent::InitRunTimeDataFromAsset(UComboSystemAsset* Asset)
{
	AllRunTimeComboData.Reset();
	RuntimeNodeByName.Reset();
	CurrentComboNodeInfoRunTimeData.Reset();
	RootComboNode.Reset();

	if (Asset)
	{
		TArray<TSharedPtr<FComboNodeInfoRunTimeData>> RuntimeNodes;

		for (const FComboNodeInfoData& Node : Asset->ComboNodes)
		{
			TSharedPtr<FComboNodeInfoRunTimeData> RuntimeNode = MakeShared<FComboNodeInfoRunTimeData>(Node);
			RuntimeNodes.Add(RuntimeNode);
			RuntimeNodeByName.Add(Node.NodeName, RuntimeNode);
		}

		for (const TSharedPtr<FComboNodeInfoRunTimeData>& RuntimeNode : RuntimeNodes)
		{
			if (!RuntimeNode.IsValid())
			{
				continue;
			}

			for (FComboNodeTransition& Transition : RuntimeNode->StaticData.Transitions)
			{
				if (TSharedPtr<FComboNodeInfoRunTimeData>* TargetNode = RuntimeNodeByName.Find(Transition.TargetSlotName))
				{
					Transition.TargetSlotPtr = *TargetNode;
				}
			}

			AllRunTimeComboData.Add(*RuntimeNode);
			if (RuntimeNode->StaticData.NodeName == TEXT("root"))
			{
				CurrentComboNodeInfoRunTimeData = RuntimeNode;
				RootComboNode = RuntimeNode;
			}
		}
	}
	
}

void UComboSystemComponent::ProcessComboSwitchFromInput(const FInputActionValue& Value, FGameplayTag InputTag,ETriggerEvent Event)
{
	if (Event == ETriggerEvent::Triggered)
	{
		TSharedPtr<FComboNodeInfoRunTimeData> NodeData = GetCurrentActiveComboNodePtr();
		
		if (NodeData.Get()->StaticData.NodeName != "root" && NodeData.Get()->StaticData.bEnableBlockWindow &&!IsNodeCanBlock(InputTag))
		{
			return;
		}
		FComboNodeTransition NextTransition	= GetCurrentNextTransitionFromInput(InputTag);
		if (NextTransition.IsValidTransition() && NextTransition.TargetSlotPtr.IsValid())
		{
			ActiveComboNode(*NextTransition.TargetSlotPtr);
		}
	}
}

void UComboSystemComponent::ProcessOnNodeAbilityEnded(const FAbilityEndedData& EndedData)
{
	if (CurrentComboNodeInfoRunTimeData.Get()->CurrentNodeSpec == EndedData.AbilitySpecHandle)
	{
		CurrentComboNodeInfoRunTimeData.Reset();
		CurrentComboNodeInfoRunTimeData = RootComboNode;
	}
}

void UComboSystemComponent::ActiveComboNode(FComboNodeInfoRunTimeData NodeData)
{
	AWcPlayerCharacter* Owner = Cast<AWcPlayerCharacter>(GetOwner());
	if (!Owner)
		return;
	UWcAscComponent* ASC = Owner->GetASCComponent();
	if (!ASC)
		return;
	if (TSharedPtr<FComboNodeInfoRunTimeData>* RuntimeNode = RuntimeNodeByName.Find(NodeData.StaticData.NodeName))
	{
		CurrentComboNodeInfoRunTimeData = *RuntimeNode;
		if (!ASC->HasWcAbility(NodeData.StaticData.AbilityClass))
		{
			FGameplayAbilitySpecHandle  Handle = ASC->GiveWcAbility(NodeData.StaticData.AbilityClass);
			CurrentComboNodeInfoRunTimeData.Get()->CurrentNodeSpec = Handle;
		}
		ASC->ActiveAbility(NodeData.StaticData.AbilityClass);
	}
}

void UComboSystemComponent::AddNodeBlockInput(FGameplayTag InputTag)
{
	NodeBlockInputTags.Add(InputTag);
}

void UComboSystemComponent::RemoveNodeBlockInput(FGameplayTag InputTag)
{
	for (auto it = NodeBlockInputTags.CreateIterator(); it; ++it)
	{
		FGameplayTag Tag = NodeBlockInputTags[it.GetIndex()];
		if (Tag == InputTag)
		{
			it.RemoveCurrent();
			return;
		}
	}
}

bool UComboSystemComponent::IsNodeCanBlock(FGameplayTag InputTag)
{
	return NodeBlockInputTags.Contains(InputTag);
}
// Called every frame
void UComboSystemComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

