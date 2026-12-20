// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemAssetEditor.h"
#include "Algo/AllOf.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphNode.h"
#include "ComboSystemGraphSchema.h"
#include "SComboFlowDebugBar.h"
#include "SComboFlowPreview.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphUtilities.h"
#include "Engine/Blueprint.h"
#include "Framework/Notifications/NotificationManager.h"
#include "GameAnimationSample/GAS/WcGameplayAbility.h"
#include "../SkillEditor/WcSkillEditor.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandList.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"
#include "GraphEditor.h"
#include "GraphEditAction.h"
#include "GraphEditorActions.h"
#include "EdGraphNode_Comment.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Docking/SDockTab.h"
#include "Styling/AppStyle.h"
#include "Widgets/Layout/SBox.h"

const FName FComboSystemAssetEditor::GraphTabId(TEXT("ComboSystemAssetEditor_Graph"));
const FName FComboSystemAssetEditor::OutlineTabId(TEXT("ComboSystemAssetEditor_Outline"));
const FName FComboSystemAssetEditor::DetailsTabId(TEXT("ComboSystemAssetEditor_Details"));
namespace
{
	// A pasted or renamed slot must not take an existing slot's runtime name.
	void EnsureUniqueSlotNames(const TArray<UEdGraphNode*>& Nodes, const UEdGraph* EditedPage)
	{
		TSet<FName> Names { NAME_None, FName(TEXT("root")) };
		TArray<UComboSystemGraphNode*> Edited;
		for (UEdGraphNode* Node : Nodes)
		{
			auto* Slot = Cast<UComboSystemGraphNode>(Node);
			if (!Slot || Slot->IsA<UComboSystemGraphEntryNode>() || Slot->IsA<UComboSystemGraphJumpNode>()) continue;
			if (Slot->GetGraph() == EditedPage) Edited.Add(Slot);
			else Names.Add(Slot->NodeData.NodeName);
		}

		// Reserve every valid name before generating replacements for duplicates.
		TArray<UComboSystemGraphNode*> Conflicts;
		for (auto* Slot : Edited)
		{
			bool bTaken;
			Names.Add(Slot->NodeData.NodeName, &bTaken);
			if (bTaken) Conflicts.Add(Slot);
		}
		int32 Index = 0;
		for (auto* Slot : Conflicts)
		{
			FName Candidate;
			do
			{
				Candidate = FName(*FString::Printf(TEXT("Combo_%d"), Index++));
			}
			while (Names.Contains(Candidate));
			Slot->Modify();
			Slot->NodeData.NodeName = Candidate;
			Names.Add(Candidate);
		}
	}
}

FComboSystemAssetEditor::~FComboSystemAssetEditor()
{
	if (ActiveGraph && GraphChangedDelegateHandle.IsValid())
	{
		ActiveGraph->RemoveOnGraphChangedHandler(GraphChangedDelegateHandle);
	}
}

void FComboSystemAssetEditor::InitComboSystemAssetEditor(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& InitToolkitHost, UComboSystemAsset* InAsset)
{
	ComboAsset = InAsset;
	EnsureGraph();
	BindGraphCommands();

	FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs DetailsViewArgs;
	DetailsViewArgs.bHideSelectionTip = true;
	DetailsViewArgs.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	DetailsView = PropertyEditorModule.CreateDetailView(DetailsViewArgs);
	DetailsView->OnFinishedChangingProperties().AddSP(this, &FComboSystemAssetEditor::OnFinishedChangingProperties);
	DetailsView->SetObject(ComboAsset);

	if (ComboAsset && ComboAsset->ComboGraph)
	{
		ActiveGraph = CastChecked<UComboSystemGraph>(ComboAsset->ComboGraph);
		GraphChangedDelegateHandle = ActiveGraph->AddOnGraphChangedHandler(FOnGraphChanged::FDelegate::CreateSP(this, &FComboSystemAssetEditor::OnGraphChanged));
		// Opening an existing flow for inspection must not rebuild or dirty its data.
		if (ComboAsset->ComboNodes.IsEmpty()) SyncAssetDataFromGraph();
	}

	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("ComboSystemAssetEditor_Layout_v3")
		->AddArea
		(
			FTabManager::NewPrimaryArea()
			->SetOrientation(Orient_Horizontal)
			->Split
			(
				FTabManager::NewStack()
				->AddTab(GraphTabId, ETabState::OpenedTab)
				->SetSizeCoefficient(0.7f)
			)
			->Split
			(
				FTabManager::NewSplitter()
				->SetOrientation(Orient_Vertical)
				->SetSizeCoefficient(0.3f)
				->Split(FTabManager::NewStack()->AddTab(OutlineTabId, ETabState::OpenedTab)->SetSizeCoefficient(0.45f))
				->Split(FTabManager::NewStack()->AddTab(DetailsTabId, ETabState::OpenedTab)->SetSizeCoefficient(0.55f))
			)
		);

	InitAssetEditor(Mode, InitToolkitHost, TEXT("ComboSystemAssetEditorApp"), Layout, true, true, InAsset);
}

FName FComboSystemAssetEditor::GetToolkitFName() const
{
	return TEXT("ComboSystemAssetEditor");
}

FText FComboSystemAssetEditor::GetBaseToolkitName() const
{
	return NSLOCTEXT("ComboSystemAssetEditor", "AppLabel", "连击技能编辑器");
}

FString FComboSystemAssetEditor::GetWorldCentricTabPrefix() const
{
	return TEXT("连击技能");
}

FLinearColor FComboSystemAssetEditor::GetWorldCentricTabColorScale() const
{
	return FLinearColor(0.18f, 0.36f, 0.72f, 1.0f);
}

void FComboSystemAssetEditor::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);

	InTabManager->RegisterTabSpawner(OutlineTabId, FOnSpawnTab::CreateSP(this, &FComboSystemAssetEditor::SpawnOutlineTab))
		.SetDisplayName(FText::FromString(TEXT("图表")))
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "GraphEditor.EventGraph_16x"));

	InTabManager->RegisterTabSpawner(GraphTabId, FOnSpawnTab::CreateSP(this, &FComboSystemAssetEditor::SpawnGraphTab))
		.SetDisplayName(NSLOCTEXT("ComboSystemAssetEditor", "GraphTab", "连击图"));

	InTabManager->RegisterTabSpawner(DetailsTabId, FOnSpawnTab::CreateSP(this, &FComboSystemAssetEditor::SpawnDetailsTab))
		.SetDisplayName(NSLOCTEXT("ComboSystemAssetEditor", "DetailsTab", "属性"));
}

void FComboSystemAssetEditor::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	InTabManager->UnregisterTabSpawner(GraphTabId);
	InTabManager->UnregisterTabSpawner(OutlineTabId);
	InTabManager->UnregisterTabSpawner(DetailsTabId);

	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);
}

void FComboSystemAssetEditor::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(ComboAsset);
	Collector.AddReferencedObject(ActiveGraph);
}

FString FComboSystemAssetEditor::GetReferencerName() const
{
	return TEXT("FComboSystemAssetEditor");
}

TSharedRef<SDockTab> FComboSystemAssetEditor::SpawnGraphTab(const FSpawnTabArgs& Args)
{
	Canvas = SNew(SBox);
	ComboPreview.Reset();
	PreviewBox = SNew(SBox).Visibility(EVisibility::Collapsed);
	DebugBar = SNew(SComboFlowDebugBar)
		.OnLocate(this, &FComboSystemAssetEditor::FocusItem);
	RebuildCanvas();
	return SNew(SDockTab)
		.Label(TAttribute<FText>::CreateSP(this, &FComboSystemAssetEditor::GetPageTitle))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[DebugBar.ToSharedRef()]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(4, 5)
				[
					SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
					.IsChecked_Lambda([this] { return bPreviewEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.ToolTipText(FText::FromString(TEXT("开启后单击技能节点，在图表右侧预览连招")))
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
					{
						bPreviewEnabled = State == ECheckBoxState::Checked;
						if (!bPreviewEnabled)
						{
							PreviewBox->SetVisibility(EVisibility::Collapsed);
							if (ComboPreview) ComboPreview->Reset();
						}
						else if (GraphEditor && GraphEditor->GetSelectedNodes().Num() == 1)
						{
							for (auto* Object : GraphEditor->GetSelectedNodes()) PreviewSelection(Cast<UEdGraphNode>(Object));
						}
					})
					[SNew(STextBlock).Text(FText::FromString(TEXT("连招预览")))]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SSplitter)
				+ SSplitter::Slot().Value(0.58f).MinSize(240.f)[Canvas.ToSharedRef()]
				+ SSplitter::Slot().Value(0.42f).MinSize(420.f)[PreviewBox.ToSharedRef()]
			]
		];
}

void FComboSystemAssetEditor::PreviewSelection(UEdGraphNode* Node)
{
	if (!bPreviewEnabled || !PreviewBox || !Node) return;
	auto* Slot = UComboSystemGraphSchema::ResolveTargetSlot(Node);
	if (!Slot) return;
	if (!ComboPreview)
	{
		SAssignNew(ComboPreview, SComboFlowPreview).OnFollow(this, &FComboSystemAssetEditor::FollowPreview);
		PreviewBox->SetContent(ComboPreview.ToSharedRef());
	}
	PreviewBox->SetVisibility(EVisibility::Visible);
	ComboPreview->Start(Slot);
}

void FComboSystemAssetEditor::FollowPreview(UEdGraphNode* Node)
{
	if (!IsValid(Node)) return;
	SwitchPage(Cast<UComboSystemGraph>(Node->GetGraph()));
	if (GraphEditor) GraphEditor->JumpToNode(Node, false, false);
}

void FComboSystemAssetEditor::OnNodeDoubleClicked(UEdGraphNode* Node)
{
	const auto* Slot = Cast<UComboSystemGraphNode>(Node);
	if (!Slot || Slot->IsA<UComboSystemGraphEntryNode>() || Slot->IsA<UComboSystemGraphJumpNode>())
	{
		return;
	}

	UClass* AbilityClass = Slot->NodeData.AbilityClass.Get();
	UBlueprint* Blueprint = AbilityClass ? Cast<UBlueprint>(AbilityClass->ClassGeneratedBy) : nullptr;
	if (!IsValid(Blueprint) || !AbilityClass->IsChildOf(UWcGameplayAbility::StaticClass()))
	{
		FNotificationInfo Info(AbilityClass
			? NSLOCTEXT("ComboFlow", "UnsupportedSkill", "技能编辑器仅支持继承自 WcGameplayAbility 的技能蓝图。")
			: NSLOCTEXT("ComboFlow", "MissingSkill", "请先在节点详情中设置技能类。"));
		Info.ExpireDuration = 3.f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}

	const TSharedPtr<FTabManager> LocalTabs = GetTabManager();
	if (TSharedPtr<SDockTab> Existing = SkillTabs.FindRef(Blueprint).Pin())
	{
		LocalTabs->DrawAttention(Existing.ToSharedRef());
		return;
	}

	const TWeakObjectPtr<UBlueprint> Key(Blueprint);
	TSharedRef<SDockTab> SkillTab = SNew(SDockTab)
		.TabRole(ETabRole::DocumentTab)
		.Label_Lambda([Key] { return FText::FromString(GetNameSafe(Key.Get())); })
		[
			WcSkillEditor::CreateContent(Blueprint)
		];
	SkillTab->SetOnTabClosed(SDockTab::FOnTabClosedCallback::CreateSPLambda(this, [this, Key](TSharedRef<SDockTab>)
	{
		SkillTabs.Remove(Key);
	}));
	SkillTabs.Add(Key, SkillTab);
	LocalTabs->InsertNewDocumentTab(GraphTabId, TEXT("ComboFlow_Skill"), FTabManager::FLiveTabSearch(GraphTabId), SkillTab);
}

void FComboSystemAssetEditor::RebuildCanvas()
{
	if (!Canvas || !ActiveGraph) return;
	TGuardValue<bool> BuildingView(bBuildingView, true);
	FGraphAppearanceInfo AppearanceInfo;

	SGraphEditor::FGraphEditorEvents GraphEvents;
	GraphEvents.OnNodeDoubleClicked.BindSP(this, &FComboSystemAssetEditor::OnNodeDoubleClicked);
	GraphEvents.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(this, &FComboSystemAssetEditor::OnSelectedNodesChanged);

	SAssignNew(GraphEditor, SGraphEditor)
		.AdditionalCommands(GraphEditorCommands)
		.Appearance(AppearanceInfo)
		.GraphEvents(GraphEvents)
		.ShowGraphStateOverlay(false)
		.GraphToEdit(ActiveGraph)
		.IsEditable(true)
		.AutoExpandActionMenu(true);

	Canvas->SetContent(GraphEditor.ToSharedRef());
	DebugBar->SetPage(ActiveGraph, GraphEditor);
	if (const auto* View = Views.Find(ActiveGraph.Get()))
	{
		GraphEditor->SetViewLocation(View->Position, View->Zoom);
	}
}

void FComboSystemAssetEditor::SwitchPage(UComboSystemGraph* Page)
{
	if (!Page || Page == ActiveGraph) return;
	if (GraphEditor)
	{
		auto& View = Views.FindOrAdd(ActiveGraph.Get());
		GraphEditor->GetViewLocation(View.Position, View.Zoom);
	}
	ActiveGraph->RemoveOnGraphChangedHandler(GraphChangedDelegateHandle);
	ActiveGraph = Page;
	GraphChangedDelegateHandle = Page->AddOnGraphChangedHandler(FOnGraphChanged::FDelegate::CreateSP(this, &FComboSystemAssetEditor::OnGraphChanged));
	DetailsView->SetObject(ComboAsset);
	RebuildCanvas();
	RefreshOutline();
}

void FComboSystemAssetEditor::PostUndo(bool bSuccess)
{
	if (!bSuccess || !ComboAsset || !ActiveGraph) return;
	auto* Main = CastChecked<UComboSystemGraph>(ComboAsset->ComboGraph);
	if (ActiveGraph != Main && !Main->SubGraphs.Contains(ActiveGraph.Get())) SwitchPage(Main);
	if (ComboPreview && bPreviewEnabled) ComboPreview->Refresh();
	RefreshOutline();
}

void FComboSystemAssetEditor::BindGraphCommands()
{
	GraphEditorCommands = MakeShared<FUICommandList>();
	GraphEditorCommands->MapAction(FGraphEditorCommands::Get().CreateComment,
		FExecuteAction::CreateSPLambda(this, [this] {
			if (!GraphEditor || !ComboAsset || !ActiveGraph) return;
			auto* Graph = ActiveGraph.Get();
			if (const auto Action = Graph->GetSchema()->GetCreateCommentAction())
			{
				const FVector2f Position = GraphEditor->GetPasteLocation2f();
				Action->PerformAction(Graph, nullptr, Position, true);
			}
		}));

	const FGenericCommands& GenericCommands = FGenericCommands::Get();
	GraphEditorCommands->MapAction(
		GenericCommands.Delete,
		FExecuteAction::CreateSP(this, &FComboSystemAssetEditor::DeleteSelectedNodes),
		FCanExecuteAction::CreateSP(this, &FComboSystemAssetEditor::CanDeleteSelectedNodes)
	);

	GraphEditorCommands->MapAction(
		GenericCommands.Copy,
		FExecuteAction::CreateSP(this, &FComboSystemAssetEditor::CopySelectedNodes),
		FCanExecuteAction::CreateSP(this, &FComboSystemAssetEditor::CanCopySelectedNodes)
	);

	GraphEditorCommands->MapAction(
		GenericCommands.Paste,
		FExecuteAction::CreateSP(this, &FComboSystemAssetEditor::PasteNodes),
		FCanExecuteAction::CreateSP(this, &FComboSystemAssetEditor::CanPasteNodes)
	);

	GraphEditorCommands->MapAction(
		GenericCommands.Duplicate,
		FExecuteAction::CreateSP(this, &FComboSystemAssetEditor::DuplicateSelectedNodes),
		FCanExecuteAction::CreateSP(this, &FComboSystemAssetEditor::CanDuplicateSelectedNodes)
	);
}

TSharedRef<SDockTab> FComboSystemAssetEditor::SpawnDetailsTab(const FSpawnTabArgs& Args)
{
	return SNew(SDockTab)
		.Label(NSLOCTEXT("ComboSystemAssetEditor", "DetailsTab", "属性"))
		[
			DetailsView.ToSharedRef()
		];
}

void FComboSystemAssetEditor::EnsureGraph()
{
	if (!ComboAsset)
	{
		return;
	}

	bool bCreatedGraph = false;
	if (!ComboAsset->ComboGraph)
	{
		ComboAsset->Modify();
		ComboAsset->ComboGraph = NewObject<UComboSystemGraph>(ComboAsset, TEXT("ComboGraph"), RF_Transactional);
		ComboAsset->ComboGraph->Schema = UComboSystemGraphSchema::StaticClass();
		ComboAsset->MarkPackageDirty();
		bCreatedGraph = true;
	}
	else if (!ComboAsset->ComboGraph->Schema)
	{
		ComboAsset->ComboGraph->Schema = UComboSystemGraphSchema::StaticClass();
	}

	bool bHasEntryNode = false;
	for (UEdGraphNode* Node : ComboAsset->ComboGraph->Nodes)
	{
		if (Cast<UComboSystemGraphEntryNode>(Node))
		{
			bHasEntryNode = true;
			break;
		}
	}

	if (!bHasEntryNode && bCreatedGraph)
	{
		ComboAsset->ComboGraph->Modify();

		UComboSystemGraphEntryNode* EntryNode = NewObject<UComboSystemGraphEntryNode>(ComboAsset->ComboGraph);
		EntryNode->SetFlags(RF_Transactional);
		EntryNode->NodePosX = 0;
		EntryNode->NodePosY = 0;
		EntryNode->NodeData.NodeName = TEXT("Entry_0");
		EntryNode->CreateNewGuid();
		EntryNode->PostPlacedNewNode();
		EntryNode->AllocateDefaultPins();

		ComboAsset->ComboGraph->AddNode(EntryNode, true, false);
		ComboAsset->ComboGraph->NotifyGraphChanged();
		ComboAsset->MarkPackageDirty();
	}
}

void FComboSystemAssetEditor::OnGraphChanged(const FEdGraphEditAction& Action)
{
	if (bBuildingView || GIsTransacting || Action.Action == GRAPHACTION_SelectNode) return;
	if (!Action.Nodes.IsEmpty() && Algo::AllOf(Action.Nodes, [](const UEdGraphNode* N) { return N && N->IsA<UEdGraphNode_Comment>(); }))
	{
		RefreshOutline();
		return;
	}
	SyncAssetDataFromGraph();
	if (ComboPreview && bPreviewEnabled) ComboPreview->Refresh();
	RefreshOutline();
}

void FComboSystemAssetEditor::OnSelectedNodesChanged(const TSet<UObject*>& NewSelection)
{
	if (!DetailsView.IsValid())
	{
		return;
	}

	if (NewSelection.Num() == 1)
	{
		for (UObject* SelectedObject : NewSelection)
		{
			DetailsView->SetObject(SelectedObject);
			PreviewSelection(Cast<UEdGraphNode>(SelectedObject));
			return;
		}
	}

	DetailsView->SetObject(ComboAsset);
}

void FComboSystemAssetEditor::OnFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	if (PropertyChangedEvent.GetNumObjectsBeingEdited() == 1 &&
		Cast<UEdGraphNode_Comment>(PropertyChangedEvent.GetObjectBeingEdited(0)))
	{
		RefreshOutline();
		return;
	}
	if (ComboAsset && ActiveGraph)
	{
		ActiveGraph->NotifyGraphChanged();
	}
}

void FComboSystemAssetEditor::SyncAssetDataFromGraph()
{
	if (!ComboAsset || !ComboAsset->ComboGraph)
	{
		return;
	}

	const auto FlowNodes = UComboSystemGraph::GetFlowNodes(ComboAsset->ComboGraph);
	EnsureUniqueSlotNames(FlowNodes, ActiveGraph);
	TMap<UComboSystemGraphNode*, int32> NodeToDataIndex;
	TMap<FGuid, UComboSystemGraphNode*> GuidToComboNode;
	TArray<FComboNodeInfoData> SyncedNodes;

	FComboNodeInfoData RootNodeData;
	RootNodeData.NodeName = TEXT("root");
	const int32 RootNodeIndex = SyncedNodes.Add(RootNodeData);

	for (UEdGraphNode* GraphNode : FlowNodes)
	{
		if (UComboSystemGraphEntryNode* EntryNode = Cast<UComboSystemGraphEntryNode>(GraphNode))
		{
			GuidToComboNode.Add(EntryNode->NodeGuid, EntryNode);
			continue;
		}

		if (UComboSystemGraphJumpNode* JumpNode = Cast<UComboSystemGraphJumpNode>(GraphNode))
		{
			GuidToComboNode.Add(JumpNode->NodeGuid, JumpNode);
			continue;
		}

		if (UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode))
		{
			GuidToComboNode.Add(ComboNode->NodeGuid, ComboNode);

			ComboNode->Modify();
			ComboNode->NodeData.Transitions.Reset();

			FComboNodeInfoData NodeData = ComboNode->NodeData;
			NodeData.Transitions.Reset();
			NodeToDataIndex.Add(ComboNode, SyncedNodes.Add(NodeData));
		}
	}

	for (UEdGraphNode* GraphNode : FlowNodes)
	{
		if (UComboSystemGraphJumpNode* JumpNode = Cast<UComboSystemGraphJumpNode>(GraphNode))
		{
			if (const UComboSystemGraphNode* TargetSlot = JumpNode->GetTargetSlot())
			{
				if (JumpNode->TargetSlotName != TargetSlot->NodeData.NodeName)
				{
					JumpNode->Modify();
					JumpNode->TargetSlotName = TargetSlot->NodeData.NodeName;
				}
			}
		}
	}

	TArray<UComboSystemGraphEdge*> InvalidEdges;
	for (UEdGraphNode* GraphNode : FlowNodes)
	{
		UComboSystemGraphEdge* EdgeNode = Cast<UComboSystemGraphEdge>(GraphNode);
		if (!EdgeNode)
		{
			continue;
		}

		UComboSystemGraphNode* SourceNode = GuidToComboNode.FindRef(EdgeNode->SourceNodeGuid);
		UComboSystemGraphNode* TargetNode = GuidToComboNode.FindRef(EdgeNode->TargetNodeGuid);
		if (!SourceNode || !TargetNode)
		{
			InvalidEdges.Add(EdgeNode);
			continue;
		}

		UEdGraphPin* SourcePin = SourceNode->FindPin(EdgeNode->SourcePinName, EGPD_Output);
		UEdGraphPin* TargetPin = TargetNode->FindPin(EdgeNode->TargetPinName, EGPD_Input);
		if (!SourcePin || !TargetPin || !SourcePin->LinkedTo.Contains(TargetPin))
		{
			InvalidEdges.Add(EdgeNode);
			continue;
		}

		const UComboSystemGraphNode* ResolvedTarget = UComboSystemGraphSchema::ResolveTargetSlot(TargetNode);
		const FName NewTargetName = ResolvedTarget ? ResolvedTarget->NodeData.NodeName : NAME_None;
		if (EdgeNode->TransitionData.TargetSlotName != NewTargetName)
		{
			EdgeNode->Modify();
			EdgeNode->TransitionData.TargetSlotName = NewTargetName;
		}
		if (!ResolvedTarget || Cast<UComboSystemGraphJumpNode>(SourceNode))
		{
			continue;
		}
		if (Cast<UComboSystemGraphEntryNode>(SourceNode))
		{
			SyncedNodes[RootNodeIndex].Transitions.Add(EdgeNode->TransitionData);
		}
		else if (const int32* SourceIndex = NodeToDataIndex.Find(SourceNode))
		{
			SourceNode->NodeData.Transitions.Add(EdgeNode->TransitionData);
			SyncedNodes[*SourceIndex].Transitions.Add(EdgeNode->TransitionData);
		}
	}

	const auto HigherPriority = [](const FComboNodeTransition& A, const FComboNodeTransition& B)
	{
		return A.Priority > B.Priority;
	};
	for (const auto& Pair : NodeToDataIndex)
	{
		Pair.Key->NodeData.Transitions.StableSort(HigherPriority);
	}
	for (auto& Node : SyncedNodes)
	{
		Node.Transitions.StableSort(HigherPriority);
		// Graph edges are editor-only. Keep runtime conditions owned by the cooked asset.
		for (auto& Edge : Node.Transitions)
		{
			for (auto*& Condition : Edge.Conditions)
			{
				if (IsValid(Condition) && Condition->GetOuter() != ComboAsset)
				{
					Condition = DuplicateObject<UComboNodeConditionBase>(Condition, ComboAsset);
				}
			}
		}
	}

	for (UComboSystemGraphEdge* InvalidEdge : InvalidEdges)
	{
		if (InvalidEdge)
		{
			InvalidEdge->Modify();
			InvalidEdge->DestroyNode();
		}
	}

	ComboAsset->Modify();
	ComboAsset->ComboNodes = MoveTemp(SyncedNodes);
	ComboAsset->MarkPackageDirty();
}

void FComboSystemAssetEditor::DeleteSelectedNodes()
{
	if (!GraphEditor.IsValid() || !ComboAsset || !ActiveGraph)
	{
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemAssetEditor", "DeleteNodesTransaction", "Delete Combo Nodes"));
	ActiveGraph->Modify();

	TSet<UObject*> NodesToDelete = GraphEditor->GetSelectedNodes();
	for (UObject* SelectedObject : GraphEditor->GetSelectedNodes())
	{
		if (UComboSystemGraphEdge* SelectedEdge = Cast<UComboSystemGraphEdge>(SelectedObject))
		{
			NodesToDelete.Add(SelectedEdge);
			continue;
		}

		if (UEdGraphNode* SelectedNode = Cast<UEdGraphNode>(SelectedObject))
		{
			const FGuid SelectedNodeGuid = SelectedNode->NodeGuid;
			for (UEdGraphNode* GraphNode : ActiveGraph->Nodes)
			{
				if (UComboSystemGraphEdge* EdgeNode = Cast<UComboSystemGraphEdge>(GraphNode))
				{
					if (EdgeNode->SourceNodeGuid == SelectedNodeGuid || EdgeNode->TargetNodeGuid == SelectedNodeGuid)
					{
						NodesToDelete.Add(EdgeNode);
					}
				}
			}

			for (UEdGraphPin* Pin : SelectedNode->Pins)
			{
				if (!Pin)
				{
					continue;
				}

				for (UEdGraphPin* LinkedPin : Pin->LinkedTo)
				{
					if (LinkedPin && Cast<UComboSystemGraphEdge>(LinkedPin->GetOwningNode()))
					{
						NodesToDelete.Add(LinkedPin->GetOwningNode());
					}
				}
			}
		}
	}

	GraphEditor->ClearSelectionSet();

	for (UObject* ObjectToDelete : NodesToDelete)
	{
		if (UComboSystemGraphEdge* EdgeToDelete = Cast<UComboSystemGraphEdge>(ObjectToDelete))
		{
			UEdGraphPin* SourcePin = nullptr;
			UEdGraphPin* TargetPin = nullptr;
			for (UEdGraphNode* GraphNode : ActiveGraph->Nodes)
			{
				if (GraphNode->NodeGuid == EdgeToDelete->SourceNodeGuid)
				{
					SourcePin = GraphNode->FindPin(EdgeToDelete->SourcePinName, EGPD_Output);
				}
				else if (GraphNode->NodeGuid == EdgeToDelete->TargetNodeGuid)
				{
					TargetPin = GraphNode->FindPin(EdgeToDelete->TargetPinName, EGPD_Input);
				}
			}

			if (SourcePin && TargetPin)
			{
				SourcePin->BreakLinkTo(TargetPin);
			}
		}

		UEdGraphNode* NodeToDelete = Cast<UEdGraphNode>(ObjectToDelete);
		if (NodeToDelete && NodeToDelete->CanUserDeleteNode())
		{
			NodeToDelete->Modify();
			NodeToDelete->DestroyNode();
		}
	}

	if (!Algo::AllOf(NodesToDelete, [](UObject* Node) { return Cast<UEdGraphNode_Comment>(Node) != nullptr; }))
	{
		ActiveGraph->NotifyGraphChanged();
	}
}

bool FComboSystemAssetEditor::CanDeleteSelectedNodes() const
{
	if (!GraphEditor.IsValid())
	{
		return false;
	}

	for (UObject* SelectedObject : GraphEditor->GetSelectedNodes())
	{
		if (const UEdGraphNode* SelectedNode = Cast<UEdGraphNode>(SelectedObject))
		{
			if (SelectedNode->CanUserDeleteNode())
			{
				return true;
			}
		}
	}

	return false;
}

void FComboSystemAssetEditor::CopySelectedNodes() const
{
	if (!GraphEditor.IsValid())
	{
		return;
	}

	FString ExportedText;
	FEdGraphUtilities::ExportNodesToText(GraphEditor->GetSelectedNodes(), ExportedText);
	FPlatformApplicationMisc::ClipboardCopy(*ExportedText);
}

bool FComboSystemAssetEditor::CanCopySelectedNodes() const
{
	if (!GraphEditor.IsValid())
	{
		return false;
	}

	for (UObject* SelectedObject : GraphEditor->GetSelectedNodes())
	{
		if (const UEdGraphNode* SelectedNode = Cast<UEdGraphNode>(SelectedObject))
		{
			if (SelectedNode->CanDuplicateNode())
			{
				return true;
			}
		}
	}

	return false;
}

void FComboSystemAssetEditor::PasteNodes()
{
	if (!GraphEditor.IsValid() || !ComboAsset || !ActiveGraph)
	{
		return;
	}

	FString TextToImport;
	FPlatformApplicationMisc::ClipboardPaste(TextToImport);
	if (TextToImport.IsEmpty())
	{
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemAssetEditor", "PasteNodesTransaction", "Paste Combo Nodes"));
	ActiveGraph->Modify();

	TSet<UEdGraphNode*> PastedNodes;
	{
		// Import temporarily uses the source GUIDs. Sync only after remapping them.
		TGuardValue<bool> Importing(bBuildingView, true);
		FEdGraphUtilities::ImportNodesFromText(ActiveGraph, TextToImport, PastedNodes);
	}

	TMap<FGuid, FGuid> PastedGuids;
	for (UEdGraphNode* PastedNode : PastedNodes)
	{
		const FGuid OriginalGuid = PastedNode->NodeGuid;
		PastedNode->CreateNewGuid();
		PastedGuids.Add(OriginalGuid, PastedNode->NodeGuid);
	}
	for (UEdGraphNode* PastedNode : PastedNodes)
	{
		if (UComboSystemGraphJumpNode* JumpNode = Cast<UComboSystemGraphJumpNode>(PastedNode))
		{
			if (const FGuid* NewTargetGuid = PastedGuids.Find(JumpNode->TargetSlotGuid))
			{
				JumpNode->TargetSlotGuid = *NewTargetGuid;
			}
		}
		if (UComboSystemGraphEdge* EdgeNode = Cast<UComboSystemGraphEdge>(PastedNode))
		{
			EdgeNode->SourceNodeGuid = PastedGuids.FindRef(EdgeNode->SourceNodeGuid);
			EdgeNode->TargetNodeGuid = PastedGuids.FindRef(EdgeNode->TargetNodeGuid);
		}
	}

	GraphEditor->ClearSelectionSet();

	TArray<UEdGraphNode*> PastedNodeArray = PastedNodes.Array();
	if (PastedNodeArray.Num() > 0)
	{
		const FVector2D PasteLocation = GraphEditor->GetPasteLocation2f();
		const FIntRect NodeBounds = FEdGraphUtilities::CalculateApproximateNodeBoundaries(PastedNodeArray);
		const FVector2D NodeCenter((NodeBounds.Min.X + NodeBounds.Max.X) * 0.5f, (NodeBounds.Min.Y + NodeBounds.Max.Y) * 0.5f);
		const FVector2D MoveDelta = PasteLocation - NodeCenter;

		for (UEdGraphNode* PastedNode : PastedNodeArray)
		{
			if (!PastedNode)
			{
				continue;
			}

			PastedNode->Modify();
			PastedNode->NodePosX += MoveDelta.X;
			PastedNode->NodePosY += MoveDelta.Y;
			PastedNode->SnapToGrid(16);
			GraphEditor->SetNodeSelection(PastedNode, true);
		}
	}

	ActiveGraph->NotifyGraphChanged();
}

bool FComboSystemAssetEditor::CanPasteNodes() const
{
	if (!ComboAsset || !ActiveGraph)
	{
		return false;
	}

	FString ClipboardContent;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardContent);
	return FEdGraphUtilities::CanImportNodesFromText(ActiveGraph, ClipboardContent);
}

void FComboSystemAssetEditor::DuplicateSelectedNodes()
{
	CopySelectedNodes();
	PasteNodes();
}

bool FComboSystemAssetEditor::CanDuplicateSelectedNodes() const
{
	return CanCopySelectedNodes();
}
