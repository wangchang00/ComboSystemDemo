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
		return NSLOCTEXT("ComboSystemGraph", "DefaultStartNodeTitle", "默认起点");
	}

	return NSLOCTEXT("ComboSystemGraph", "EntryNodeTitle", "默认起点");
}

FLinearColor UComboSystemGraphEntryNode::GetNodeTitleColor() const
{
	return FLinearColor(0.32f, 0.28f, 0.48f, 1.0f);
}

void UComboSystemGraphEntryNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	UEdGraphNode::GetNodeContextMenuActions(Menu, Context);
}

bool UComboSystemGraphEntryNode::GetCanRenameNode() const
{
	return false;
}
