// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphSchema.h"

#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphNode.h"
#include "EdGraph/EdGraph.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "ComboSystemGraphSchema"

namespace
{
	bool IsComboNodeNameAvailable(const UEdGraph* Graph, const FName NodeName, const bool bEntryNode)
	{
		if (!Graph || NodeName.IsNone() || (!bEntryNode && NodeName == TEXT("root")))
		{
			return false;
		}

		for (UEdGraphNode* GraphNode : Graph->Nodes)
		{
			const UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode);
			if (!ComboNode)
			{
				continue;
			}

			if (!bEntryNode && Cast<UComboSystemGraphEntryNode>(ComboNode))
			{
				continue;
			}

			if (ComboNode->NodeData.NodeName == NodeName)
			{
				return false;
			}
		}

		return true;
	}

	FName MakeUniqueComboNodeName(const UEdGraph* Graph, const TCHAR* BaseName, const bool bEntryNode)
	{
		for (int32 Index = 0; Index < 10000; ++Index)
		{
			const FName CandidateName(*FString::Printf(TEXT("%s_%d"), BaseName, Index));
			if (IsComboNodeNameAvailable(Graph, CandidateName, bEntryNode))
			{
				return CandidateName;
			}
		}

		return MakeUniqueObjectName(const_cast<UEdGraph*>(Graph), UComboSystemGraphNode::StaticClass(), FName(BaseName));
	}
}

UEdGraphNode* FComboGraphSchemaAction_NewNode::PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2D Location, bool bSelectNewNode)
{
	if (!ParentGraph)
	{
		return nullptr;
	}

	const FScopedTransaction Transaction(LOCTEXT("CreateComboNodeTransaction", "Create Combo Node"));
	ParentGraph->Modify();

	UComboSystemGraphNode* NewNode = bCreateEntryNode
		? NewObject<UComboSystemGraphEntryNode>(ParentGraph)
		: NewObject<UComboSystemGraphNode>(ParentGraph);
	NewNode->SetFlags(RF_Transactional);
	NewNode->NodePosX = Location.X;
	NewNode->NodePosY = Location.Y;
	NewNode->NodeData.NodeName = bCreateEntryNode
		? MakeUniqueComboNodeName(ParentGraph, TEXT("Entry"), true)
		: MakeUniqueComboNodeName(ParentGraph, TEXT("Combo"), false);
	NewNode->CreateNewGuid();
	NewNode->PostPlacedNewNode();
	NewNode->AllocateDefaultPins();

	ParentGraph->AddNode(NewNode, true, bSelectNewNode);

	if (FromPin)
	{
		if (FromPin->Direction == EGPD_Output)
		{
			if (UEdGraphPin* NewInputPin = NewNode->GetInputPin())
			{
				ParentGraph->GetSchema()->TryCreateConnection(FromPin, NewInputPin);
			}
		}
		else if (FromPin->Direction == EGPD_Input)
		{
			const TArray<UEdGraphPin*> NewOutputPins = NewNode->GetOutputPins();
			if (NewOutputPins.Num() > 0)
			{
				ParentGraph->GetSchema()->TryCreateConnection(NewOutputPins[0], FromPin);
			}
		}
	}

	ParentGraph->NotifyGraphChanged();

	return NewNode;
}

void UComboSystemGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	const TSharedPtr<FComboGraphSchemaAction_NewNode> NewNodeAction = MakeShared<FComboGraphSchemaAction_NewNode>(
		LOCTEXT("ComboCategory", "Combo"),
		LOCTEXT("CreateComboNode", "Create Combo Node"),
		LOCTEXT("CreateComboNodeTooltip", "Create a new combo node."),
		0
	);
	ContextMenuBuilder.AddAction(NewNodeAction);

	const TSharedPtr<FComboGraphSchemaAction_NewNode> NewEntryNodeAction = MakeShared<FComboGraphSchemaAction_NewNode>(
		LOCTEXT("ComboCategory", "Combo"),
		LOCTEXT("CreateEntryNode", "Create Entry Node"),
		LOCTEXT("CreateEntryNodeTooltip", "Create a new combo entry node."),
		1
	);
	NewEntryNodeAction->bCreateEntryNode = true;
	ContextMenuBuilder.AddAction(NewEntryNodeAction);
}

const FPinConnectionResponse UComboSystemGraphSchema::CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const
{
	if (!A || !B)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("InvalidPins", "Invalid pins."));
	}

	if (A->GetOwningNode() == B->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameNode", "Cannot connect a node to itself."));
	}

	if (A->Direction == B->Direction)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameDirection", "Input pins must connect to output pins."));
	}

	const UEdGraphPin* OutputPin = A->Direction == EGPD_Output ? A : B;
	const UEdGraphPin* InputPin = A->Direction == EGPD_Input ? A : B;
	const UEdGraphNode* OutputNode = OutputPin->GetOwningNode();
	const UEdGraphNode* InputNode = InputPin->GetOwningNode();

	if (!Cast<UComboSystemGraphNode>(OutputNode) || !Cast<UComboSystemGraphNode>(InputNode))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("ComboNodesOnly", "Only combo nodes can be directly connected."));
	}

	if (Cast<UComboSystemGraphEntryNode>(InputNode))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("EntryInputDisallowed", "Entry nodes cannot have input connections."));
	}

	return FPinConnectionResponse(CONNECT_RESPONSE_MAKE_WITH_CONVERSION_NODE, LOCTEXT("CreateTransition", "Create transition."));
}

bool UComboSystemGraphSchema::TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const
{
	return CreateTransitionConnection(A, B);
}

bool UComboSystemGraphSchema::CreateAutomaticConversionNodeAndConnections(UEdGraphPin* A, UEdGraphPin* B) const
{
	return CreateTransitionConnection(A, B);
}

bool UComboSystemGraphSchema::CreateTransitionConnection(UEdGraphPin* A, UEdGraphPin* B) const
{
	if (CanCreateConnection(A, B).Response == CONNECT_RESPONSE_DISALLOW)
	{
		return false;
	}

	UEdGraphPin* OutputPin = A->Direction == EGPD_Output ? A : B;
	UEdGraphPin* InputPin = A->Direction == EGPD_Input ? A : B;
	UComboSystemGraphNode* SourceNode = Cast<UComboSystemGraphNode>(OutputPin->GetOwningNode());
	UComboSystemGraphNode* TargetNode = Cast<UComboSystemGraphNode>(InputPin->GetOwningNode());

	if (!SourceNode || !TargetNode || !OutputPin->GetOwningNode()->GetGraph())
	{
		return false;
	}

	const FScopedTransaction Transaction(LOCTEXT("CreateComboTransitionTransaction", "Create Combo Transition"));
	UEdGraph* Graph = OutputPin->GetOwningNode()->GetGraph();
	Graph->Modify();
	SourceNode->Modify();
	TargetNode->Modify();

	for (UEdGraphNode* GraphNode : Graph->Nodes)
	{
		UComboSystemGraphEdge* ExistingEdge = Cast<UComboSystemGraphEdge>(GraphNode);
		if (ExistingEdge
			&& ExistingEdge->SourceNodeGuid == SourceNode->NodeGuid
			&& ExistingEdge->TargetNodeGuid == TargetNode->NodeGuid
			&& ExistingEdge->SourcePinName == OutputPin->PinName
			&& ExistingEdge->TargetPinName == InputPin->PinName)
		{
			OutputPin->MakeLinkTo(InputPin);
			return true;
		}
	}

	UComboSystemGraphEdge* EdgeNode = NewObject<UComboSystemGraphEdge>(Graph);
	EdgeNode->SetFlags(RF_Transactional);
	EdgeNode->NodePosX = (SourceNode->NodePosX + TargetNode->NodePosX) * 0.5f;
	EdgeNode->NodePosY = (SourceNode->NodePosY + TargetNode->NodePosY) * 0.5f;
	EdgeNode->EdgeAlpha = 0.5f;
	EdgeNode->EdgeYOffset = 0.0f;
	EdgeNode->SourceNodeGuid = SourceNode->NodeGuid;
	EdgeNode->TargetNodeGuid = TargetNode->NodeGuid;
	EdgeNode->SourcePinName = OutputPin->PinName;
	EdgeNode->TargetPinName = InputPin->PinName;
	EdgeNode->TransitionData.TargetSlotName = TargetNode->NodeData.NodeName;
	EdgeNode->CreateNewGuid();
	EdgeNode->PostPlacedNewNode();
	EdgeNode->AllocateDefaultPins();

	OutputPin->MakeLinkTo(InputPin);
	Graph->AddNode(EdgeNode, false, false);

	Graph->NotifyGraphChanged();

	return true;
}

#undef LOCTEXT_NAMESPACE
