// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphSchema.h"

#include "ComboSystemGraph.h"
#include "ConnectionDrawingPolicy.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphNode.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphNode_Comment.h"
#include "GraphEditor.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "ComboSystemGraphSchema"

namespace
{
	class FComboWirePolicy final : public FConnectionDrawingPolicy
	{
	public:
		using FConnectionDrawingPolicy::FConnectionDrawingPolicy;
		virtual void DetermineWiringStyle(UEdGraphPin* Output, UEdGraphPin* Input, FConnectionParams& Params) override
		{
			FConnectionDrawingPolicy::DetermineWiringStyle(Output, Input, Params);
			if (!Output || !Input || !Output->GetOwningNode() || !Input->GetOwningNode()) return;
			const auto* Graph = Cast<UComboSystemGraph>(Output->GetOwningNode()->GetGraph());
			const auto* Edge = Graph ? (Graph->ActiveSlot.IsNone() ? Graph->PreviewEdge.Get() : Graph->RecentEdge.Get()) : nullptr;
			if (Edge && Edge->SourceNodeGuid == Output->GetOwningNode()->NodeGuid && Edge->SourcePinName == Output->PinName
				&& Edge->TargetNodeGuid == Input->GetOwningNode()->NodeGuid)
			{
				Params.WireColor = FLinearColor(0.08f, 0.92f, 0.57f);
				Params.WireThickness = 3.5f;
			}
			else if (HoveredPins.Num() == 0)
			{
				Params.WireColor = FLinearColor(0.32f, 0.45f, 0.60f);
				Params.WireThickness = 1.7f;
			}
		}
	};
}

FConnectionDrawingPolicy* UComboSystemGraphSchema::CreateConnectionDrawingPolicy(int32 Back, int32 Front,
	float Zoom, const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) const
{
	return new FComboWirePolicy(Back, Front, Zoom, Clip, Elements);
}

namespace
{
	bool IsComboNodeNameAvailable(const UEdGraph* Graph, const FName NodeName, const bool bEntryNode)
	{
		if (!Graph || NodeName.IsNone() || (!bEntryNode && NodeName == TEXT("root")))
		{
			return false;
		}

		for (UEdGraphNode* GraphNode : UComboSystemGraph::GetFlowNodes(Graph))
		{
			const UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode);
			if (!ComboNode || Cast<UComboSystemGraphJumpNode>(ComboNode))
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

	const FScopedTransaction Transaction(LOCTEXT("CreateComboNodeTransaction", "创建技能槽"));
	ParentGraph->Modify();

	UComboSystemGraphNode* NewNode = nullptr;
	if (bCreateJumpNode)
	{
		UComboSystemGraphJumpNode* JumpNode = NewObject<UComboSystemGraphJumpNode>(ParentGraph);
		JumpNode->TargetSlotGuid = JumpTargetNodeGuid;
		if (const UComboSystemGraphNode* TargetSlot = JumpNode->GetTargetSlot())
		{
			JumpNode->TargetSlotName = TargetSlot->NodeData.NodeName;
		}
		NewNode = JumpNode;
	}
	else
	{
		NewNode = bCreateEntryNode
			? NewObject<UComboSystemGraphEntryNode>(ParentGraph)
			: NewObject<UComboSystemGraphNode>(ParentGraph);
	}
	NewNode->SetFlags(RF_Transactional);
	NewNode->NodePosX = Location.X;
	NewNode->NodePosY = Location.Y;
	if (!bCreateJumpNode)
	{
		NewNode->NodeData.NodeName = bCreateEntryNode
			? MakeUniqueComboNodeName(ParentGraph, TEXT("Entry"), true)
			: MakeUniqueComboNodeName(ParentGraph, TEXT("Combo"), false);
	}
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

namespace
{
	struct FComboAddCommentAction : FEdGraphSchemaAction
	{
		FComboAddCommentAction()
			: FEdGraphSchemaAction(LOCTEXT("ComboCategory", "连击"), LOCTEXT("CommentAction", "创建注释框"),
				LOCTEXT("CommentHelp", "为选中的节点添加注释框，或在画布上创建空注释框。快捷键 C"), 0)
		{}

		virtual UEdGraphNode* PerformAction(UEdGraph* Graph, UEdGraphPin*, const FVector2f& Location, bool bSelect) override
		{
			if (!Graph) return nullptr;
			auto* Comment = NewObject<UEdGraphNode_Comment>();
			Comment->NodeComment = TEXT("注释");
			FVector2f Position = Location;
			FSlateRect Bounds;
			const auto View = SGraphEditor::FindGraphEditorForGraph(Graph);
			if (View && View->GetBoundsForSelectedNodes(Bounds, 48.f))
			{
				Comment->SetBounds(Bounds);
				Position = FVector2f(Comment->NodePosX, Comment->NodePosY);
			}
			return FEdGraphSchemaAction_NewNode::SpawnNodeFromTemplate(Graph, Comment, Position, bSelect);
		}
	};
}

TSharedPtr<FEdGraphSchemaAction> UComboSystemGraphSchema::GetCreateCommentAction() const
{
	return MakeShared<FComboAddCommentAction>();
}

void UComboSystemGraphSchema::GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const
{
	if (!ContextMenuBuilder.FromPin) ContextMenuBuilder.AddAction(GetCreateCommentAction());
	const TSharedPtr<FComboGraphSchemaAction_NewNode> NewNodeAction = MakeShared<FComboGraphSchemaAction_NewNode>(
		LOCTEXT("ComboCategory", "连击"),
		LOCTEXT("CreateComboNode", "创建技能槽"),
		LOCTEXT("CreateComboNodeTooltip", "创建一个新的连击技能槽。"),
		0
	);
	ContextMenuBuilder.AddAction(NewNodeAction);

	const TSharedPtr<FComboGraphSchemaAction_NewNode> NewEntryNodeAction = MakeShared<FComboGraphSchemaAction_NewNode>(
		LOCTEXT("ComboCategory", "连击"),
		LOCTEXT("CreateEntryNode", "创建默认起点"),
		LOCTEXT("CreateEntryNodeTooltip", "创建连击流程的默认起点标识。"),
		1
	);
	NewEntryNodeAction->bCreateEntryNode = true;
	ContextMenuBuilder.AddAction(NewEntryNodeAction);

	if (!ContextMenuBuilder.FromPin || ContextMenuBuilder.FromPin->Direction == EGPD_Output)
	{
		const TSharedPtr<FComboGraphSchemaAction_NewNode> JumpAction = MakeShared<FComboGraphSchemaAction_NewNode>(
			LOCTEXT("ComboCategory", "连击"), LOCTEXT("CreateJumpNode", "创建跳转节点"),
			LOCTEXT("CreateJumpNodeTooltip", "创建一个真实技能槽的别名，仅有输入，没有出口。"), 2);
		JumpAction->bCreateJumpNode = true;
		ContextMenuBuilder.AddAction(JumpAction);

		for (const UEdGraphNode* Node : UComboSystemGraph::GetFlowNodes(ContextMenuBuilder.CurrentGraph))
		{
			const UComboSystemGraphNode* Slot = ResolveTargetSlot(Node);
			if (!Slot || Slot != Node)
			{
				continue;
			}
			const TSharedPtr<FComboGraphSchemaAction_NewNode> TargetAction = MakeShared<FComboGraphSchemaAction_NewNode>(
				LOCTEXT("JumpCategory", "连击|跳转节点"),
				FText::Format(LOCTEXT("CreateJumpToSlot", "跳转到 {0}"), FText::FromName(Slot->NodeData.NodeName)),
				LOCTEXT("CreateJumpNodeTooltip", "创建一个真实技能槽的别名，仅有输入，没有出口。"), 2);
			TargetAction->bCreateJumpNode = true;
			TargetAction->JumpTargetNodeGuid = Slot->NodeGuid;
			ContextMenuBuilder.AddAction(TargetAction);
		}
	}
}

UComboSystemGraphNode* UComboSystemGraphSchema::ResolveTargetSlot(const UEdGraphNode* Node)
{
	if (const UComboSystemGraphJumpNode* JumpNode = Cast<UComboSystemGraphJumpNode>(Node))
	{
		return JumpNode->GetTargetSlot();
	}
	if (Cast<UComboSystemGraphEntryNode>(Node))
	{
		return nullptr;
	}
	return const_cast<UComboSystemGraphNode*>(Cast<UComboSystemGraphNode>(Node));
}

bool UComboSystemGraphSchema::CanUseJumpTarget(const UComboSystemGraphJumpNode* JumpNode, const UComboSystemGraphNode* TargetSlot)
{
	if (!JumpNode || !TargetSlot || !JumpNode->GetGraph())
	{
		return true;
	}
	const UEdGraph* Graph = JumpNode->GetGraph();
	const auto FlowNodes = UComboSystemGraph::GetFlowNodes(Graph);
	for (const UEdGraphNode* Node : Graph->Nodes)
	{
		const UComboSystemGraphEdge* IncomingEdge = Cast<UComboSystemGraphEdge>(Node);
		if (!IncomingEdge || IncomingEdge->TargetNodeGuid != JumpNode->NodeGuid)
		{
			continue;
		}
		const UEdGraphNode* Source = nullptr;
		for (const UEdGraphNode* Candidate : Graph->Nodes)
		{
			if (Candidate && Candidate->NodeGuid == IncomingEdge->SourceNodeGuid)
			{
				Source = Candidate;
				break;
			}
		}
		if (Source == TargetSlot)
		{
			return false;
		}
		for (const UEdGraphNode* Candidate : FlowNodes)
		{
			const UComboSystemGraphEdge* OtherEdge = Cast<UComboSystemGraphEdge>(Candidate);
			if (!OtherEdge || OtherEdge == IncomingEdge || OtherEdge->TargetNodeGuid == JumpNode->NodeGuid)
			{
				continue;
			}
			const UEdGraphNode* OtherSource = nullptr;
			const UEdGraphNode* OtherTarget = nullptr;
			for (const UEdGraphNode* OtherNode : OtherEdge->GetGraph()->Nodes)
			{
				if (OtherNode && OtherNode->NodeGuid == OtherEdge->SourceNodeGuid) OtherSource = OtherNode;
				if (OtherNode && OtherNode->NodeGuid == OtherEdge->TargetNodeGuid) OtherTarget = OtherNode;
			}
			if (ResolveTargetSlot(OtherTarget) == TargetSlot && (Source == OtherSource
				|| (Cast<UComboSystemGraphEntryNode>(Source) && Cast<UComboSystemGraphEntryNode>(OtherSource))))
			{
				return false;
			}
		}
	}
	return true;
}

const FPinConnectionResponse UComboSystemGraphSchema::CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const
{
	if (!A || !B)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("InvalidPins", "引脚无效。"));
	}

	if (A->GetOwningNode()->GetGraph() != B->GetOwningNode()->GetGraph())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("DifferentPages", "跨图表请使用跳转节点。"));
	}

	if (A->GetOwningNode() == B->GetOwningNode())
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameNode", "不能将节点连接到自身。"));
	}

	if (A->Direction == B->Direction)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("SameDirection", "输入引脚必须连接到输出引脚。"));
	}

	const UEdGraphPin* OutputPin = A->Direction == EGPD_Output ? A : B;
	const UEdGraphPin* InputPin = A->Direction == EGPD_Input ? A : B;
	const UEdGraphNode* OutputNode = OutputPin->GetOwningNode();
	const UEdGraphNode* InputNode = InputPin->GetOwningNode();

	if (!Cast<UComboSystemGraphNode>(OutputNode) || !Cast<UComboSystemGraphNode>(InputNode))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("ComboNodesOnly", "只能连接连击图节点。"));
	}

	if (Cast<UComboSystemGraphEntryNode>(InputNode))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("EntryInputDisallowed", "默认起点不能有输入连接。"));
	}

	const UComboSystemGraphNode* SourceComboNode = Cast<UComboSystemGraphNode>(OutputNode);
	const UComboSystemGraphNode* TargetComboNode = Cast<UComboSystemGraphNode>(InputNode);
	if (Cast<UComboSystemGraphJumpNode>(SourceComboNode))
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("JumpHasNoOutput", "跳转节点不能拥有出口。"));
	}
	const UComboSystemGraphNode* ResolvedTarget = ResolveTargetSlot(TargetComboNode);
	if (!ResolvedTarget)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("JumpTargetMissing", "请先为跳转节点选择真实技能槽。"));
	}
	if (SourceComboNode == ResolvedTarget)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("JumpToSelf", "不能通过跳转节点连接到自身。"));
	}
	const bool bSourceIsEntry = Cast<UComboSystemGraphEntryNode>(SourceComboNode) != nullptr;
	const UEdGraph* Graph = SourceComboNode ? SourceComboNode->GetGraph() : nullptr;

	if (OutputPin->LinkedTo.Num() > 0)
	{
		return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, bSourceIsEntry
			? LOCTEXT("EntrySingleTarget", "默认起点等同统一 Root；每个入口只能连接一个技能槽。")
			: LOCTEXT("OutputSingleTarget", "此出口已有连接；请先添加新的出口，再连接其他技能槽。"));
	}

	if (Graph && SourceComboNode && TargetComboNode)
	{
		for (const UEdGraphNode* GraphNode : UComboSystemGraph::GetFlowNodes(Graph))
		{
			const UComboSystemGraphEdge* ExistingEdge = Cast<UComboSystemGraphEdge>(GraphNode);
			if (!ExistingEdge)
			{
				continue;
			}
			const UEdGraphNode* ExistingTarget = nullptr;
			for (const UEdGraphNode* CandidateNode : ExistingEdge->GetGraph()->Nodes)
			{
				if (CandidateNode && CandidateNode->NodeGuid == ExistingEdge->TargetNodeGuid)
				{
					ExistingTarget = CandidateNode;
					break;
				}
			}
			if (ResolveTargetSlot(ExistingTarget) != ResolvedTarget)
			{
				continue;
			}

			if (ExistingEdge->SourceNodeGuid == SourceComboNode->NodeGuid)
			{
				return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, bSourceIsEntry
					? LOCTEXT("DuplicateRootTarget", "多个默认起点共享同一个 Root，不能重复连接同一技能槽。")
					: LOCTEXT("DuplicateSlotTarget", "同一技能槽不能重复连接到同一个目标槽。"));
			}

			if (bSourceIsEntry)
			{
				const UEdGraphNode* ExistingSourceNode = nullptr;
				for (const UEdGraphNode* CandidateNode : ExistingEdge->GetGraph()->Nodes)
				{
					if (CandidateNode && CandidateNode->NodeGuid == ExistingEdge->SourceNodeGuid)
					{
						ExistingSourceNode = CandidateNode;
						break;
					}
				}
				if (Cast<UComboSystemGraphEntryNode>(ExistingSourceNode))
				{
					return FPinConnectionResponse(CONNECT_RESPONSE_DISALLOW, LOCTEXT("DuplicateRootTarget", "多个默认起点共享同一个 Root，不能重复连接同一技能槽。"));
				}
			}
		}
	}

	return FPinConnectionResponse(CONNECT_RESPONSE_MAKE_WITH_CONVERSION_NODE, LOCTEXT("CreateTransition", "创建过渡。"));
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

	const FScopedTransaction Transaction(LOCTEXT("CreateComboTransitionTransaction", "创建连击过渡"));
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
	EdgeNode->TransitionData.TargetSlotName = ResolveTargetSlot(TargetNode)->NodeData.NodeName;
	EdgeNode->CreateNewGuid();
	EdgeNode->PostPlacedNewNode();
	EdgeNode->AllocateDefaultPins();

	OutputPin->MakeLinkTo(InputPin);
	Graph->AddNode(EdgeNode, false, false);

	Graph->NotifyGraphChanged();

	return true;
}

#undef LOCTEXT_NAMESPACE
