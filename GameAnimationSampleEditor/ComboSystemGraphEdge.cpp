// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphEdge.h"

#include "EdGraph/EdGraph.h"

void UComboSystemGraphEdge::AllocateDefaultPins()
{
	Pins.Reset();
}

FText UComboSystemGraphEdge::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	TArray<FString> DisplayParts;

	if (TransitionData.InputTag.IsValid())
	{
		DisplayParts.Add(TransitionData.InputTag.ToString());
	}
	else
	{
		DisplayParts.Add(TEXT("No InputTag"));
	}

	DisplayParts.Add(FString::Printf(TEXT("Priority: %d"), TransitionData.Priority));

	TArray<FString> ConditionNames;
	for (UComboNodeConditionBase* Condition : TransitionData.Conditions)
	{
		if (Condition)
		{
			ConditionNames.Add(Condition->GetConditionDebugDisplayName());
		}
	}

	if (ConditionNames.Num() > 0)
	{
		DisplayParts.Add(FString::Printf(TEXT("Conditions: %s"), *FString::Join(ConditionNames, TEXT(", "))));
	}
	else
	{
		DisplayParts.Add(TEXT("No Conditions"));
	}

	return FText::FromString(FString::Join(DisplayParts, TEXT("\n")));
}

void UComboSystemGraphEdge::DestroyNode()
{
	BreakLinkedPins();
	Super::DestroyNode();
}

void UComboSystemGraphEdge::BreakLinkedPins()
{
	UEdGraph* Graph = GetGraph();
	if (!Graph)
	{
		return;
	}

	UEdGraphPin* SourcePin = nullptr;
	UEdGraphPin* TargetPin = nullptr;

	for (UEdGraphNode* GraphNode : Graph->Nodes)
	{
		if (!GraphNode)
		{
			continue;
		}

		if (GraphNode->NodeGuid == SourceNodeGuid)
		{
			SourcePin = GraphNode->FindPin(SourcePinName, EGPD_Output);
		}
		else if (GraphNode->NodeGuid == TargetNodeGuid)
		{
			TargetPin = GraphNode->FindPin(TargetPinName, EGPD_Input);
		}
	}

	if (SourcePin && TargetPin && SourcePin->LinkedTo.Contains(TargetPin))
	{
		SourcePin->BreakLinkTo(TargetPin);
	}
}
