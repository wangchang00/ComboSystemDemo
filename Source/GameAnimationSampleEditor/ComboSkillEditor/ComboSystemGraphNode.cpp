// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphNode.h"

#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraph.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "EdGraph/EdGraphPin.h"
#include "ScopedTransaction.h"
#include "Misc/MessageDialog.h"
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

		for (UEdGraphNode* GraphNode : UComboSystemGraph::GetFlowNodes(Graph))
		{
			const UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode);
			if (!ComboNode || ComboNode == CurrentNode || Cast<UComboSystemGraphEntryNode>(ComboNode) || Cast<UComboSystemGraphJumpNode>(ComboNode))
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

	return NSLOCTEXT("ComboSystemGraph", "ComboNodeTitle", "技能槽");
}

FLinearColor UComboSystemGraphNode::GetNodeTitleColor() const
{
	return FLinearColor(0.12f, 0.42f, 0.52f, 1.0f);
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

	FToolMenuSection& Section = Menu->AddSection(TEXT("ComboNode"), NSLOCTEXT("ComboSystemGraph", "ComboNodeMenu", "技能槽"));
	Section.AddMenuEntry(
		TEXT("AddOutputPin"),
		NSLOCTEXT("ComboSystemGraph", "AddOutputPin", "添加出口"),
		NSLOCTEXT("ComboSystemGraph", "AddOutputPinTooltip", "为此技能槽添加一个过渡出口。"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateUObject(const_cast<UComboSystemGraphNode*>(this), &UComboSystemGraphNode::AddOutputPin))
	);

	for (const UEdGraphPin* OutputPin : GetOutputPins())
	{
		if (!OutputPin)
		{
			continue;
		}

		const FName PinName = OutputPin->PinName;
		const FText EntryLabel = FText::Format(
			NSLOCTEXT("ComboSystemGraph", "RemoveOutputPinEntry", "删除{0}"),
			GetOutputPinLabel(PinName));
		Section.AddMenuEntry(
			FName(*FString::Printf(TEXT("RemoveOutputPin_%s"), *PinName.ToString())),
			EntryLabel,
			NSLOCTEXT("ComboSystemGraph", "RemoveOutputPinTooltip", "删除此出口及其连接的过渡。"),
			FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([WeakNode = TWeakObjectPtr<UComboSystemGraphNode>(const_cast<UComboSystemGraphNode*>(this)), PinName]()
			{
				if (UComboSystemGraphNode* Node = WeakNode.Get())
				{
					Node->RemoveOutputPin(PinName);
				}
			})));
	}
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

FText UComboSystemGraphNode::GetOutputPinLabel(FName PinName) const
{
	int32 Index = 0;
	for (const UEdGraphPin* Pin : Pins)
	{
		if (Pin && Pin->Direction == EGPD_Output)
		{
			++Index;
			if (Pin->PinName == PinName)
			{
				return FText::Format(NSLOCTEXT("ComboSystemGraph", "OutputLabel", "出口 {0}"), Index);
			}
		}
	}
	return FText::FromName(PinName);
}

void UComboSystemGraphNode::AddOutputPin()
{
	if (IsA<UComboSystemGraphJumpNode>())
	{
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemGraph", "AddOutputPinTransaction", "添加连击过渡出口"));
	Modify();

	int32 OutputIndex = GetOutputPins().Num();
	FName PinName;
	do
	{
		PinName = FName(*FString::Printf(TEXT("Out_%d"), OutputIndex++));
	}
	while (FindPin(PinName));
	CreatePin(EGPD_Output, TEXT("Combo"), PinName);

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyGraphChanged();
	}
}

void UComboSystemGraphNode::RemoveOutputPin(FName PinName)
{
	UEdGraphPin* OutputPin = FindPin(PinName, EGPD_Output);
	if (!OutputPin)
	{
		return;
	}

	if (!OutputPin->LinkedTo.IsEmpty())
	{
		const FText Prompt = FText::Format(NSLOCTEXT("ComboSystemGraph", "ConfirmRemoveOutput",
			"删除「{0}」的{1}？关联的 {2} 条过渡也会被删除。"),
			GetNodeTitle(ENodeTitleType::ListView), GetOutputPinLabel(PinName), OutputPin->LinkedTo.Num());
		if (FMessageDialog::Open(EAppMsgType::YesNo, EAppReturnType::No, Prompt) != EAppReturnType::Yes)
		{
			return;
		}
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemGraph", "RemoveOutputPinTransaction", "删除连击过渡出口"));
	Modify();
	OutputPin->Modify();

	if (UEdGraph* Graph = GetGraph())
	{
		TArray<UComboSystemGraphEdge*> EdgesToRemove;
		for (UEdGraphNode* GraphNode : Graph->Nodes)
		{
			if (UComboSystemGraphEdge* EdgeNode = Cast<UComboSystemGraphEdge>(GraphNode))
			{
				if (EdgeNode->SourceNodeGuid == NodeGuid && EdgeNode->SourcePinName == PinName)
				{
					EdgesToRemove.Add(EdgeNode);
				}
			}
		}

		for (UComboSystemGraphEdge* EdgeNode : EdgesToRemove)
		{
			if (EdgeNode)
			{
				EdgeNode->Modify();
				EdgeNode->DestroyNode();
			}
		}
	}

	OutputPin->BreakAllPinLinks();
	RemovePin(OutputPin);

	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyGraphChanged();
	}
}
