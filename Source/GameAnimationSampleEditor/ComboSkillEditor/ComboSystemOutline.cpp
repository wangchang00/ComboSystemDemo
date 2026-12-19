#include "ComboSystemAssetEditor.h"
#include "Algo/Count.h"
#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"
#include "GraphEditor.h"
#include "EdGraphNode_Comment.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SDockTab> FComboSystemAssetEditor::SpawnOutlineTab(const FSpawnTabArgs&)
{
	auto Tab = SNew(SDockTab).Label(FText::FromString(TEXT("图表")))
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
		[
			SNew(SButton).Text(FText::FromString(TEXT("+ 新建图表"))).HAlign(HAlign_Center)
			.ToolTipText(FText::FromString(TEXT("新建独立画布。各图表共享起点和技能槽，可使用跳转节点跨图流转。")))
			.OnClicked(this, &FComboSystemAssetEditor::AddPage)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 0)
		[
			SNew(SBox).MaxDesiredHeight(126)
			[ SNew(SScrollBox) + SScrollBox::Slot()[ SAssignNew(PagesBox, SVerticalBox) ] ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(5)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SSearchBox)
				.HintText(FText::FromString(TEXT("搜索所有图表")))
				.ToolTipText(FText::FromString(TEXT("按节点名、技能、输入标签、条件或注释搜索，回车定位首条结果。")))
				.InitialText(FText::FromString(Filter))
				.OnTextChanged(this, &FComboSystemAssetEditor::FilterOutline)
				.OnTextCommitted(this, &FComboSystemAssetEditor::CommitSearch)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
			[
				SNew(SButton).Text(FText::FromString(TEXT("整理节点")))
				.ToolTipText(FText::FromString(TEXT("从左到右整理选中的技能节点，未选择时整理当前图表。注释框保持原位。可撤销。")))
				.IsEnabled(this, &FComboSystemAssetEditor::CanArrangeNodes)
				.OnClicked(this, &FComboSystemAssetEditor::ArrangeNodes)
			]
		]
		+ SVerticalBox::Slot().FillHeight(1)
		[ SAssignNew(Outline, SScrollBox) ]
	];
	RefreshPages();
	RefreshOutline();
	return Tab;
}

void FComboSystemAssetEditor::FilterOutline(const FText& Text)
{
	Filter = Text.ToString().TrimStartAndEnd();
	RefreshOutline();
	if (Outline) Outline->ScrollToStart();
}

void FComboSystemAssetEditor::CommitSearch(const FText&, ETextCommit::Type Commit)
{
	if (Commit == ETextCommit::OnEnter) FocusItem(FirstMatch);
}

FReply FComboSystemAssetEditor::FocusItem(TWeakObjectPtr<UEdGraphNode> Node)
{
	if (Node.IsValid())
	{
		OpenPage(Cast<UComboSystemGraph>(Node->GetGraph()));
		if (GraphEditor && Node->GetGraph() == ActiveGraph) GraphEditor->JumpToNode(Node.Get());
	}
	return FReply::Handled();
}

void FComboSystemAssetEditor::RefreshOutline()
{
	if (!Outline || !ComboAsset || !ActiveGraph) return;
	Outline->ClearChildren();
	FirstMatch.Reset();
	TArray<UEdGraphNode*> Nodes;
	if (Filter.IsEmpty())
	{
		for (UEdGraphNode* Node : ActiveGraph->Nodes) Nodes.Add(Node);
	}
	else Nodes = UComboSystemGraph::GetFlowNodes(ActiveGraph);
	TMap<FGuid, FString> Names;
	for (UEdGraphNode* Node : Nodes)
	{
		if (Node) Names.Add(Node->NodeGuid, Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
	}
	const TCHAR* Titles[] = {TEXT("技能槽"), TEXT("起点"), TEXT("跳转"), TEXT("流转"), TEXT("注释")};
	struct FItem { UEdGraphNode* Node; FString Label; FString Description; };
	TArray<FItem> Groups[UE_ARRAY_COUNT(Titles)];
	for (UEdGraphNode* Node : Nodes)
	{
		if (!Node) continue;
		int32 Group = 0;
		FString Label = Names.FindRef(Node->NodeGuid);
		FString Detail;
		if (const auto* Edge = Cast<UComboSystemGraphEdge>(Node))
		{
			Group = 3;
			const auto& Data = Edge->TransitionData;
			Detail = Label + TEXT("  ") + Edge->GetConditionLabel();
			Label = Names.FindRef(Edge->SourceNodeGuid) + TEXT(" → ") + Data.TargetSlotName.ToString() + TEXT("   ") + Edge->GetTriggerLabel() + FString::Printf(TEXT("  ·  优先级 %d"), Data.Priority);
			for (auto* Condition : Data.Conditions)
			{
				if (IsValid(Condition)) Detail += TEXT("  ") + Condition->GetConditionDebugDisplayName();
			}
		}
		else if (const auto* Slot = Cast<UComboSystemGraphNode>(Node))
		{
			if (Slot->IsA<UComboSystemGraphEntryNode>())
			{
				Group = 1;
				for (UEdGraphNode* Candidate : Node->GetGraph()->Nodes)
				{
					const auto* Out = Cast<UComboSystemGraphEdge>(Candidate);
					if (Out && Out->SourceNodeGuid == Node->NodeGuid) Label += TEXT(" → ") + Out->TransitionData.TargetSlotName.ToString();
				}
			}
			else if (Slot->IsA<UComboSystemGraphJumpNode>()) Group = 2;
			else Detail = GetNameSafe(Slot->NodeData.AbilityClass.Get());
		}
		else if (Node->IsA<UEdGraphNode_Comment>())
		{
			Group = 4;
			Label = Node->NodeComment;
			Detail = CastChecked<UEdGraphNode_Comment>(Node)->NodeDetails.ToString();
		}
		else continue;
		if (Group != 4 && !Node->NodeComment.IsEmpty()) Detail += TEXT("  ") + Node->NodeComment;
		if (!Filter.IsEmpty() && !Label.Contains(Filter) && !Detail.Contains(Filter)) continue;
		if (!Filter.IsEmpty())
		{
			if (const auto* Page = Cast<UComboSystemGraph>(Node->GetGraph())) Label = Page->PageName + TEXT(" / ") + Label;
		}
		Groups[Group].Add(FItem{Node, Label, Detail});
	}
	for (int32 Group = 0; Group < UE_ARRAY_COUNT(Titles); ++Group)
	{
		auto& Items = Groups[Group];
		if (Items.IsEmpty()) continue;
		Items.StableSort([](const FItem& A, const FItem& B) { return A.Label < B.Label; });
		if (!FirstMatch.IsValid()) FirstMatch = Items[0].Node;
		auto Rows = SNew(SVerticalBox);
		for (const FItem& Item : Items)
		{
			TWeakObjectPtr<UEdGraphNode> WeakNode(Item.Node);
			Rows->AddSlot().AutoHeight()
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ContentPadding(FMargin(14, 3))
				.ToolTipText(FText::FromString(Item.Description.IsEmpty() ? Item.Label : Item.Label + TEXT("\n") + Item.Description))
				.OnClicked(this, &FComboSystemAssetEditor::FocusItem, WeakNode)
				[
					SNew(STextBlock).Text_Lambda([WeakNode, Group, bLocal = Filter.IsEmpty(), Label = FText::FromString(Item.Label)] {
						return bLocal && Group == 4 && WeakNode.IsValid() ? FText::FromString(WeakNode->NodeComment) : Label;
					}).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.ColorAndOpacity_Lambda([WeakNode, Group] {
						auto* N = WeakNode.Get();
						auto* G = N ? Cast<UComboSystemGraph>(N->GetGraph()) : nullptr;
						if (G && ((Group == 0 && CastChecked<UComboSystemGraphNode>(N)->NodeData.NodeName == G->ActiveSlot)
							|| G->RecentEdge.Get() == N)) return FSlateColor(FLinearColor(0.15f, 0.95f, 0.58f));
						return FSlateColor::UseForeground();
					})
				]
			];
		}
		Outline->AddSlot().Padding(3, 1)
		[
			SNew(SExpandableArea)
			.AreaTitle(FText::FromString(FString::Printf(TEXT("%s   %d"), Titles[Group], Items.Num())))
			.InitiallyCollapsed(Filter.IsEmpty() && Group > 0)
			.BodyContent()[ Rows ]
		];
	}
	if (!FirstMatch.IsValid())
	{
		Outline->AddSlot().Padding(10)[SNew(STextBlock).Text(FText::FromString(TEXT("没有匹配的节点")))];
	}
}

bool FComboSystemAssetEditor::CanArrangeNodes() const
{
	if (!GraphEditor) return false;
	const auto& Selection = GraphEditor->GetSelectedNodes();
	return Selection.IsEmpty() || Algo::CountIf(Selection, [](UObject* Node) {
		return Cast<UComboSystemGraphNode>(Node) != nullptr;
	}) >= 2;
}

FReply FComboSystemAssetEditor::ArrangeNodes()
{
	if (!GraphEditor || !ComboAsset || !ActiveGraph) return FReply::Handled();
	auto* Graph = ActiveGraph.Get();
	const auto Selection = GraphEditor->GetSelectedNodes();
	TArray<UComboSystemGraphNode*> Pending;
	TMultiMap<FGuid, FGuid> Parents;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Slot = Cast<UComboSystemGraphNode>(Node))
		{
			if (Selection.IsEmpty() || Selection.Contains(Slot)) Pending.Add(Slot);
		}
		else if (auto* Edge = Cast<UComboSystemGraphEdge>(Node)) Parents.Add(Edge->TargetNodeGuid, Edge->SourceNodeGuid);
	}
	if (Pending.Num() < 2) return FReply::Handled();
	Pending.StableSort([](const UComboSystemGraphNode& A, const UComboSystemGraphNode& B)
	{
		return A.NodePosY == B.NodePosY ? A.NodePosX < B.NodePosX : A.NodePosY < B.NodePosY;
	});
	const FScopedTransaction Transaction(FText::FromString(TEXT("整理连招节点")));
	Graph->Modify();
	int32 X = MAX_int32;
	int32 Top = MAX_int32;
	TSet<FGuid> Remaining;
	for (auto* Slot : Pending)
	{
		Remaining.Add(Slot->NodeGuid);
		X = FMath::Min(X, Slot->NodePosX);
		Top = FMath::Min(Top, Slot->NodePosY);
	}
	while (!Pending.IsEmpty())
	{
		TArray<UComboSystemGraphNode*> Column;
		for (auto* Slot : Pending)
		{
			bool bReady = true;
			for (auto It = Parents.CreateConstKeyIterator(Slot->NodeGuid); It; ++It)
			{
				if (Remaining.Contains(It.Value())) { bReady = false; break; }
			}
			if (bReady) Column.Add(Slot);
		}
		// Break cycles deterministically without editing links.
		if (Column.IsEmpty()) Column.Add(Pending[0]);
		int32 Y = Top;
		for (auto* Slot : Column)
		{
			Slot->Modify();
			Slot->NodePosX = X;
			Slot->NodePosY = Y;
			Y += FMath::Max(160, 96 + Slot->Pins.Num() * 24);
			Pending.RemoveSingle(Slot);
			Remaining.Remove(Slot->NodeGuid);
		}
		X += 512;
	}
	GraphEditor->NotifyGraphChanged();
	GraphEditor->ZoomToFit(!Selection.IsEmpty());
	return FReply::Handled();
}
