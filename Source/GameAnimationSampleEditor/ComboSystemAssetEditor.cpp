// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemAssetEditor.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphNode.h"
#include "ComboSystemGraphSchema.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphUtilities.h"
#include "Framework/Commands/GenericCommands.h"
#include "Framework/Commands/UICommandList.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"
#include "GraphEditor.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Docking/SDockTab.h"

const FName FComboSystemAssetEditor::GraphTabId(TEXT("ComboSystemAssetEditor_Graph"));
const FName FComboSystemAssetEditor::DetailsTabId(TEXT("ComboSystemAssetEditor_Details"));
namespace
{
	constexpr float TransitionEdgeYOffsetLimit = 160.0f;

	bool IsNormalComboNodeNameUsed(const UEdGraph* Graph, const UComboSystemGraphNode* CurrentNode, const FName NodeName)
	{
		if (!Graph || NodeName.IsNone() || NodeName == TEXT("root"))
		{
			return true;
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

	FName MakeUniqueNormalComboNodeName(const UEdGraph* Graph)
	{
		for (int32 Index = 0; Index < 10000; ++Index)
		{
			const FName CandidateName(*FString::Printf(TEXT("Combo_%d"), Index));
			if (!IsNormalComboNodeNameUsed(Graph, nullptr, CandidateName))
			{
				return CandidateName;
			}
		}

		return MakeUniqueObjectName(const_cast<UEdGraph*>(Graph), UComboSystemGraphNode::StaticClass(), TEXT("Combo"));
	}
}

FComboSystemAssetEditor::~FComboSystemAssetEditor()
{
	if (ComboAsset && ComboAsset->ComboGraph && GraphChangedDelegateHandle.IsValid())
	{
		ComboAsset->ComboGraph->RemoveOnGraphChangedHandler(GraphChangedDelegateHandle);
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
		GraphChangedDelegateHandle = ComboAsset->ComboGraph->AddOnGraphChangedHandler(FOnGraphChanged::FDelegate::CreateSP(this, &FComboSystemAssetEditor::OnGraphChanged));
		SyncAssetDataFromGraph();
	}

	const TSharedRef<FTabManager::FLayout> Layout = FTabManager::NewLayout("ComboSystemAssetEditor_Layout_v1")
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
				FTabManager::NewStack()
				->AddTab(DetailsTabId, ETabState::OpenedTab)
				->SetSizeCoefficient(0.3f)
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
	return NSLOCTEXT("ComboSystemAssetEditor", "AppLabel", "Combo System");
}

FString FComboSystemAssetEditor::GetWorldCentricTabPrefix() const
{
	return TEXT("Combo System");
}

FLinearColor FComboSystemAssetEditor::GetWorldCentricTabColorScale() const
{
	return FLinearColor(0.18f, 0.36f, 0.72f, 1.0f);
}

void FComboSystemAssetEditor::RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	FAssetEditorToolkit::RegisterTabSpawners(InTabManager);

	InTabManager->RegisterTabSpawner(GraphTabId, FOnSpawnTab::CreateSP(this, &FComboSystemAssetEditor::SpawnGraphTab))
		.SetDisplayName(NSLOCTEXT("ComboSystemAssetEditor", "GraphTab", "Graph"));

	InTabManager->RegisterTabSpawner(DetailsTabId, FOnSpawnTab::CreateSP(this, &FComboSystemAssetEditor::SpawnDetailsTab))
		.SetDisplayName(NSLOCTEXT("ComboSystemAssetEditor", "DetailsTab", "Details"));
}

void FComboSystemAssetEditor::UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager)
{
	InTabManager->UnregisterTabSpawner(GraphTabId);
	InTabManager->UnregisterTabSpawner(DetailsTabId);

	FAssetEditorToolkit::UnregisterTabSpawners(InTabManager);
}

void FComboSystemAssetEditor::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObject(ComboAsset);
}

FString FComboSystemAssetEditor::GetReferencerName() const
{
	return TEXT("FComboSystemAssetEditor");
}

TSharedRef<SDockTab> FComboSystemAssetEditor::SpawnGraphTab(const FSpawnTabArgs& Args)
{
	FGraphAppearanceInfo AppearanceInfo;
	AppearanceInfo.CornerText = NSLOCTEXT("ComboSystemAssetEditor", "GraphCornerText", "COMBO");

	SGraphEditor::FGraphEditorEvents GraphEvents;
	GraphEvents.OnSelectionChanged = SGraphEditor::FOnSelectionChanged::CreateSP(this, &FComboSystemAssetEditor::OnSelectedNodesChanged);

	return SNew(SDockTab)
		.Label(NSLOCTEXT("ComboSystemAssetEditor", "GraphTab", "Graph"))
		[
			SAssignNew(GraphEditor, SGraphEditor)
			.AdditionalCommands(GraphEditorCommands)
			.Appearance(AppearanceInfo)
			.GraphEvents(GraphEvents)
			.GraphToEdit(ComboAsset ? ComboAsset->ComboGraph : nullptr)
			.IsEditable(true)
			.AutoExpandActionMenu(true)
		];
}

void FComboSystemAssetEditor::BindGraphCommands()
{
	GraphEditorCommands = MakeShared<FUICommandList>();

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
		.Label(NSLOCTEXT("ComboSystemAssetEditor", "DetailsTab", "Details"))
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

	if (!ComboAsset->ComboGraph)
	{
		ComboAsset->Modify();
		ComboAsset->ComboGraph = NewObject<UComboSystemGraph>(ComboAsset, TEXT("ComboGraph"), RF_Transactional);
		ComboAsset->ComboGraph->Schema = UComboSystemGraphSchema::StaticClass();
		ComboAsset->MarkPackageDirty();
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

	if (!bHasEntryNode)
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
	SyncAssetDataFromGraph();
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
			return;
		}
	}

	DetailsView->SetObject(ComboAsset);
}

void FComboSystemAssetEditor::OnFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent)
{
	SyncAssetDataFromGraph();

	if (ComboAsset && ComboAsset->ComboGraph)
	{
		ComboAsset->ComboGraph->NotifyGraphChanged();
	}
}

void FComboSystemAssetEditor::SyncAssetDataFromGraph()
{
	if (!ComboAsset || !ComboAsset->ComboGraph)
	{
		return;
	}

	TMap<UComboSystemGraphNode*, int32> NodeToDataIndex;
	TMap<FGuid, UComboSystemGraphNode*> GuidToComboNode;
	TArray<FComboNodeInfoData> SyncedNodes;

	FComboNodeInfoData RootNodeData;
	RootNodeData.NodeName = TEXT("root");
	const int32 RootNodeIndex = SyncedNodes.Add(RootNodeData);

	for (UEdGraphNode* GraphNode : ComboAsset->ComboGraph->Nodes)
	{
		if (UComboSystemGraphEntryNode* EntryNode = Cast<UComboSystemGraphEntryNode>(GraphNode))
		{
			GuidToComboNode.Add(EntryNode->NodeGuid, EntryNode);
			continue;
		}

		if (UComboSystemGraphNode* ComboNode = Cast<UComboSystemGraphNode>(GraphNode))
		{
			GuidToComboNode.Add(ComboNode->NodeGuid, ComboNode);

			if (IsNormalComboNodeNameUsed(ComboAsset->ComboGraph, ComboNode, ComboNode->NodeData.NodeName))
			{
				ComboNode->Modify();
				ComboNode->NodeData.NodeName = MakeUniqueNormalComboNodeName(ComboAsset->ComboGraph);
			}

			ComboNode->NodeData.Transitions.Reset();

			FComboNodeInfoData NodeData = ComboNode->NodeData;
			NodeData.Transitions.Reset();
			NodeToDataIndex.Add(ComboNode, SyncedNodes.Add(NodeData));
		}
	}

	TArray<UComboSystemGraphEdge*> InvalidEdges;
	for (UEdGraphNode* GraphNode : ComboAsset->ComboGraph->Nodes)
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

		UpdateTransitionEdgePosition(EdgeNode, SourceNode, TargetNode);

		EdgeNode->TransitionData.TargetSlotName = TargetNode->NodeData.NodeName;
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

	SyncedNodes[RootNodeIndex].Transitions.Sort([](const FComboNodeTransition& A, const FComboNodeTransition& B)
	{
		return A.Priority > B.Priority;
	});

	for (const TPair<UComboSystemGraphNode*, int32>& NodeIndexPair : NodeToDataIndex)
	{
		if (NodeIndexPair.Key)
		{
			NodeIndexPair.Key->NodeData.Transitions.Sort([](const FComboNodeTransition& A, const FComboNodeTransition& B)
			{
				return A.Priority > B.Priority;
			});
		}

		SyncedNodes[NodeIndexPair.Value].Transitions.Sort([](const FComboNodeTransition& A, const FComboNodeTransition& B)
		{
			return A.Priority > B.Priority;
		});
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

void FComboSystemAssetEditor::UpdateTransitionEdgePosition(UComboSystemGraphEdge* EdgeNode, const UComboSystemGraphNode* SourceNode, const UComboSystemGraphNode* TargetNode) const
{
	if (!EdgeNode || !SourceNode || !TargetNode)
	{
		return;
	}

	const FVector2D SourcePosition(SourceNode->NodePosX, SourceNode->NodePosY);
	const FVector2D TargetPosition(TargetNode->NodePosX, TargetNode->NodePosY);
	const FVector2D LineDelta = TargetPosition - SourcePosition;

	float EdgeAlpha = EdgeNode->EdgeAlpha;
	if (!FMath::IsNearlyZero(LineDelta.X))
	{
		EdgeAlpha = (static_cast<float>(EdgeNode->NodePosX) - SourcePosition.X) / LineDelta.X;
	}
	EdgeAlpha = FMath::Clamp(EdgeAlpha, 0.0f, 1.0f);

	const FVector2D LinePosition = SourcePosition + LineDelta * EdgeAlpha;
	const float EdgeYOffset = FMath::Clamp(static_cast<float>(EdgeNode->NodePosY) - LinePosition.Y, -TransitionEdgeYOffsetLimit, TransitionEdgeYOffsetLimit);

	EdgeNode->Modify();
	EdgeNode->EdgeAlpha = EdgeAlpha;
	EdgeNode->EdgeYOffset = EdgeYOffset;
	EdgeNode->NodePosX = LinePosition.X;
	EdgeNode->NodePosY = LinePosition.Y + EdgeYOffset;
}

void FComboSystemAssetEditor::DeleteSelectedNodes()
{
	if (!GraphEditor.IsValid() || !ComboAsset || !ComboAsset->ComboGraph)
	{
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemAssetEditor", "DeleteNodesTransaction", "Delete Combo Nodes"));
	ComboAsset->ComboGraph->Modify();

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
			for (UEdGraphNode* GraphNode : ComboAsset->ComboGraph->Nodes)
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
			for (UEdGraphNode* GraphNode : ComboAsset->ComboGraph->Nodes)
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

	ComboAsset->ComboGraph->NotifyGraphChanged();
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
	if (!GraphEditor.IsValid() || !ComboAsset || !ComboAsset->ComboGraph)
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
	ComboAsset->ComboGraph->Modify();

	TSet<UEdGraphNode*> PastedNodes;
	FEdGraphUtilities::ImportNodesFromText(ComboAsset->ComboGraph, TextToImport, PastedNodes);

	GraphEditor->ClearSelectionSet();

	TArray<UEdGraphNode*> PastedNodeArray = PastedNodes.Array();
	if (PastedNodeArray.Num() > 0)
	{
		const FVector2D PasteLocation = GraphEditor->GetPasteLocation();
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

	ComboAsset->ComboGraph->NotifyGraphChanged();
}

bool FComboSystemAssetEditor::CanPasteNodes() const
{
	if (!ComboAsset || !ComboAsset->ComboGraph)
	{
		return false;
	}

	FString ClipboardContent;
	FPlatformApplicationMisc::ClipboardPaste(ClipboardContent);
	return FEdGraphUtilities::CanImportNodesFromText(ComboAsset->ComboGraph, ClipboardContent);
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
