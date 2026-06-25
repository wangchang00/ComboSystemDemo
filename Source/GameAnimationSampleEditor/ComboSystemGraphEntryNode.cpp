// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphEntryNode.h"

void UComboSystemGraphEntryNode::AllocateDefaultPins()
{
	if (GetOutputPins().Num() == 0)
	{
		CreatePin(EGPD_Output, TEXT("Combo"), TEXT("Out"));
	}
}

FText UComboSystemGraphEntryNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (!NodeData.NodeName.IsNone())
	{
		return FText::FromName(NodeData.NodeName);
	}

	return NSLOCTEXT("ComboSystemGraph", "EntryNodeTitle", "Entry");
}

void UComboSystemGraphEntryNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	UEdGraphNode::GetNodeContextMenuActions(Menu, Context);
}

bool UComboSystemGraphEntryNode::GetCanRenameNode() const
{
	return true;
}
