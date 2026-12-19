#include "ComboSystemGraphJumpNode.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphSchema.h"
#include "EdGraph/EdGraph.h"
#include "UObject/UnrealType.h"

TArray<FString> UComboSystemGraphJumpNode::GetTargetSlotOptions() const
{
	TArray<FString> Options;
	if (const UEdGraph* Graph = GetGraph())
	{
		for (const UEdGraphNode* Node : UComboSystemGraph::GetFlowNodes(Graph))
		{
			const UComboSystemGraphNode* Slot = Cast<UComboSystemGraphNode>(Node);
			if (Slot && !Slot->IsA<UComboSystemGraphEntryNode>() && !Slot->IsA<UComboSystemGraphJumpNode>())
			{
				if (UComboSystemGraphSchema::CanUseJumpTarget(this, Slot))
				{
					Options.Add(Slot->NodeData.NodeName.ToString());
				}
			}
		}
	}
	Options.Sort();
	return Options;
}

UComboSystemGraphNode* UComboSystemGraphJumpNode::GetTargetSlot() const
{
	if (const UEdGraph* Graph = GetGraph())
	{
		for (UEdGraphNode* Node : UComboSystemGraph::GetFlowNodes(Graph))
		{
			UComboSystemGraphNode* Slot = Cast<UComboSystemGraphNode>(Node);
			if (Slot && !Slot->IsA<UComboSystemGraphEntryNode>() && !Slot->IsA<UComboSystemGraphJumpNode>()
				&& Slot->NodeGuid == TargetSlotGuid)
			{
				return Slot;
			}
		}
	}
	return nullptr;
}

void UComboSystemGraphJumpNode::AllocateDefaultPins()
{
	CreatePin(EGPD_Input, TEXT("Combo"), TEXT("In"));
}

FText UComboSystemGraphJumpNode::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	if (const UComboSystemGraphNode* Slot = GetTargetSlot())
	{
		return FText::Format(NSLOCTEXT("ComboSystemGraph", "JumpSlotTitle", "跳转：{0}"), FText::FromName(Slot->NodeData.NodeName));
	}
	return TargetSlotGuid.IsValid()
		? NSLOCTEXT("ComboSystemGraph", "JumpSlotInvalidTitle", "跳转（目标已失效）")
		: NSLOCTEXT("ComboSystemGraph", "JumpSlotMissingTitle", "跳转（未指定目标）");
}

FLinearColor UComboSystemGraphJumpNode::GetNodeTitleColor() const
{
	return FLinearColor(0.20f, 0.42f, 0.22f, 1.0f);
}

void UComboSystemGraphJumpNode::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	UEdGraphNode::GetNodeContextMenuActions(Menu, Context);
}

void UComboSystemGraphJumpNode::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(UComboSystemGraphJumpNode, TargetSlotName))
	{
		const FGuid PreviousTargetGuid = TargetSlotGuid;
		const UComboSystemGraphNode* PreviousTarget = GetTargetSlot();
		TargetSlotGuid.Invalidate();
		if (const UEdGraph* Graph = GetGraph())
		{
			for (UEdGraphNode* Node : UComboSystemGraph::GetFlowNodes(Graph))
			{
				const UComboSystemGraphNode* Slot = Cast<UComboSystemGraphNode>(Node);
				if (Slot && !Slot->IsA<UComboSystemGraphEntryNode>() && !Slot->IsA<UComboSystemGraphJumpNode>()
					&& Slot->NodeData.NodeName == TargetSlotName)
				{
					TargetSlotGuid = Slot->NodeGuid;
					break;
				}
			}
		}
		if (!UComboSystemGraphSchema::CanUseJumpTarget(this, GetTargetSlot()))
		{
			TargetSlotGuid = PreviousTargetGuid;
			TargetSlotName = PreviousTarget ? PreviousTarget->NodeData.NodeName : NAME_None;
		}
	}
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
