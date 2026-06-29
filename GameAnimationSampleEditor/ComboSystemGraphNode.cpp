// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphNode.h"

#include "ComboSystemGraphEntryNode.h"
#include "ScopedTransaction.h"
#include "ToolMenu.h"

namespace
{
	bool IsReservedComboNodeName(const FName NodeName)
	{
		return NodeName.IsNone() || NodeName == TEXT("root");
	}

	bool IsComboNodeNameUsed(const UEdGraph* Graph, const UComboSystemGraphNode* CurrentNode, const FName NodeName)
	{
		if (!Graph)
		{
			return false;
		}

		for (UEdGraphNode* GraphNode : Graph->Nodes)
		{
			const UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode);
			if (!ComboNode || ComboNode == CurrentNode || Cast<UComboSystemGraphEntryNode>(ComboNode))
			{
				continue;
			}

			if (ComboNode->NodeData.NodeName == NodeName)
			{
				return true;
			}
		}

		return false;
	}
}

void UComboSystemGraphNode::AllocateDefaultPins()
{
	CreatePin(EGPD_Input, TEXT("Combo"), TEXT("In"));

	if (GetOutputPins().Num() == 0)
	{
		AddOutputPin();
	}
}

FText UComboSystemGraphNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (!NodeData.NodeName.IsNone())
	{
		return FText::FromName(NodeData.NodeName);
	}

	return NSLOCTEXT("ComboSystemGraph", "ComboNodeTitle", "Combo Node");
}

void UComboSystemGraphNode::OnRenameNode(const FString& NewName)
{
	const FName NewNodeName(*NewName);
	if (!Cast<UComboSystemGraphEntryNode>(this) && (IsReservedComboNodeName(NewNodeName) || IsComboNodeNameUsed(GetGraph(), this, NewNodeName)))
	{
		return;
	}

	Modify();
	NodeData.NodeName = NewNodeName;

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyGraphChanged();
	}
}

bool UComboSystemGraphNode::CanUserDeleteNode() const
{
	return true;
}

bool UComboSystemGraphNode::CanDuplicateNode() const
{
	return true;
}

bool UComboSystemGraphNode::GetCanRenameNode() const
{
	return true;
}

void UComboSystemGraphNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	Super::GetNodeContextMenuActions(Menu, Context);

	FToolMenuSection& Section = Menu->AddSection(TEXT("ComboNode"), NSLOCTEXT("ComboSystemGraph", "ComboNodeMenu", "Combo Node"));
	Section.AddMenuEntry(
		TEXT("AddOutputPin"),
		NSLOCTEXT("ComboSystemGraph", "AddOutputPin", "Add Output Pin"),
		NSLOCTEXT("ComboSystemGraph", "AddOutputPinTooltip", "Add a transition output pin to this combo node."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateUObject(const_cast<UComboSystemGraphNode*>(this), &UComboSystemGraphNode::AddOutputPin))
	);
}

UEdGraphPin* UComboSystemGraphNode::GetInputPin() const
{
	for (UEdGraphPin* Pin : Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input)
		{
			return Pin;
		}
	}

	return nullptr;
}

TArray<UEdGraphPin*> UComboSystemGraphNode::GetOutputPins() const
{
	TArray<UEdGraphPin*> OutputPins;
	for (UEdGraphPin* Pin : Pins)
	{
		if (Pin && Pin->Direction == EGPD_Output)
		{
			OutputPins.Add(Pin);
		}
	}

	return OutputPins;
}

void UComboSystemGraphNode::AddOutputPin()
{
	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemGraph", "AddOutputPinTransaction", "Add Combo Output Pin"));
	Modify();

	const int32 OutputIndex = GetOutputPins().Num();
	const FName PinName(*FString::Printf(TEXT("Out_%d"), OutputIndex));
	CreatePin(EGPD_Output, TEXT("Combo"), PinName);

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyGraphChanged();
	}
}
