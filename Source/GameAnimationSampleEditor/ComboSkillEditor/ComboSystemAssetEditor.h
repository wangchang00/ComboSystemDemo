// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "UObject/GCObject.h"
#include "EditorUndoClient.h"

class IDetailsView;
class SGraphEditor;
class UComboSystemAsset;
class UEdGraph;
class UEdGraphNode;
class UComboSystemGraph;
struct FEdGraphEditAction;
struct FPropertyChangedEvent;

class FComboSystemAssetEditor : public FAssetEditorToolkit, public FGCObject, public FSelfRegisteringEditorUndoClient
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
	friend class FComboPagesTest;
	TSharedRef<SDockTab> SpawnGraphTab(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnDetailsTab(const FSpawnTabArgs& Args);
	TSharedRef<SDockTab> SpawnOutlineTab(const FSpawnTabArgs& Args);
	void RefreshOutline();
	TSharedRef<SWidget> MakePageHeader(UComboSystemGraph* Page);
	FText GetPageTitle() const;
	void RebuildCanvas();
	void OnNodeDoubleClicked(UEdGraphNode* Node);
	TMap<TWeakObjectPtr<class UBlueprint>, TWeakPtr<SDockTab>> SkillTabs;
	void SwitchPage(UComboSystemGraph* Page);
	FReply AddPage();
	FReply OpenPage(TWeakObjectPtr<UComboSystemGraph> Page);
	FReply DeletePage(TWeakObjectPtr<UComboSystemGraph> Page);
	bool VerifyPageName(const FText& Text, FText& Error, TWeakObjectPtr<UComboSystemGraph> Page) const;
	void RenamePage(const FText& Text, ETextCommit::Type Commit, TWeakObjectPtr<UComboSystemGraph> Page);
	virtual void PostUndo(bool bSuccess) override;
	virtual void PostRedo(bool bSuccess) override { PostUndo(bSuccess); }

	TObjectPtr<UComboSystemGraph> ActiveGraph = nullptr;
	TSharedPtr<class SBox> Canvas;
	TSharedPtr<class SComboFlowDebugBar> DebugBar;
	TSharedPtr<class SComboFlowPreview> ComboPreview;
	TSharedPtr<class SBox> PreviewBox;
	bool bPreviewEnabled = true;
	void PreviewSelection(UEdGraphNode* Node);
	void FollowPreview(UEdGraphNode* Node);
	TSet<TWeakObjectPtr<UComboSystemGraph>> CollapsedPages;
	TSharedPtr<class SExpandableArea> GraphSection;
	TSharedPtr<class SSearchBox> OutlineSearch;
	struct FPageView { FVector2f Position = FVector2f::ZeroVector; float Zoom = 1.f; };
	TMap<TWeakObjectPtr<UComboSystemGraph>, FPageView> Views;
	void FilterOutline(const FText& Text);
	bool CanArrangeNodes() const;
	FReply ArrangeNodes();
	TSharedPtr<class SScrollBox> Outline;
	FString Filter;
	TWeakObjectPtr<class UEdGraphNode> FirstMatch;
	bool bBuildingView = false;
	void CommitSearch(const FText& Text, ETextCommit::Type Commit);
	FReply FocusItem(TWeakObjectPtr<UEdGraphNode> Node);
	void BindGraphCommands();
	void EnsureGraph();
	void OnGraphChanged(const FEdGraphEditAction& Action);
	void OnSelectedNodesChanged(const TSet<UObject*>& NewSelection);
	void OnFinishedChangingProperties(const FPropertyChangedEvent& PropertyChangedEvent);
	void SyncAssetDataFromGraph();
	void DeleteSelectedNodes();
	bool CanDeleteSelectedNodes() const;
	void CopySelectedNodes() const;
	bool CanCopySelectedNodes() const;
	void PasteNodes();
	bool CanPasteNodes() const;
	void DuplicateSelectedNodes();
	bool CanDuplicateSelectedNodes() const;

	static const FName GraphTabId;
	static const FName OutlineTabId;
	static const FName DetailsTabId;

	TObjectPtr<UComboSystemAsset> ComboAsset;
	TSharedPtr<IDetailsView> DetailsView;
	TSharedPtr<SGraphEditor> GraphEditor;
	TSharedPtr<FUICommandList> GraphEditorCommands;
	FDelegateHandle GraphChangedDelegateHandle;
};
