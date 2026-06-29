// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UObject/GCObject.h"

class IDetailsView;
class SGraphEditor;
class UComboSystemAsset;
class UEdGraph;
struct FEdGraphEditAction;
struct FPropertyChangedEvent;

class FComboSystemAssetEditor : public FAssetEditorToolkit, public FGCObject
{
public:
	~FComboSystemAssetEditor();

	void InitComboSystemAssetEditor(const EToolkitMode::Type Mode, const TSharedPtr<IToolkitHost>& InitToolkitHost, UComboSystemAsset* InAsset);

	virtual FName GetToolkitFName() const override;
	virtual FText GetBaseToolkitName() const override;
	virtual FString GetWorldCentricTabPrefix() const override;
	virtual FLinearColor GetWorldCentricTabColorScale() const override;
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& InTabManager) override;
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override;

private:
	TSharedRef<SDockTab> SpawnGraphTab(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnDetailsTab(const FSpawnTabArgs& Args);
	void BindGraphCommands();
	void EnsureGraph();
	void OnGraphChanged(const FEdGraphEditAction& Action);
	void OnSelectedNodesChanged(const TSet<UObject*>& NewSelection);
	void OnFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void SyncAssetDataFromGraph();
	void UpdateTransitionEdgePosition(class UComboSystemGraphEdge* EdgeNode, const class UComboSystemGraphNode* SourceNode, const class UComboSystemGraphNode* TargetNode) const;
	void DeleteSelectedNodes();
	bool CanDeleteSelectedNodes() const;
	void CopySelectedNodes() const;
	bool CanCopySelectedNodes() const;
	void PasteNodes();
	bool CanPasteNodes() const;
	void DuplicateSelectedNodes();
	bool CanDuplicateSelectedNodes() const;

	static const FName GraphTabId;
	static const FName DetailsTabId;

	TObjectPtr<UComboSystemAsset> ComboAsset;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<SGraphEditor> GraphEditor;
	TSharedPtr<FUICommandList> GraphEditorCommands;
	FDelegateHandle GraphChangedDelegateHandle;
};
