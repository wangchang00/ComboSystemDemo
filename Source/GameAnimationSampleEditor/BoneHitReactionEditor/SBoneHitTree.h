#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"

class SBoneHitTree final : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FNameEvent, FName);
	DECLARE_DELEGATE_OneParam(FSelectionEvent, const TArray<FName>&);
	SLATE_BEGIN_ARGS(SBoneHitTree) {}
		SLATE_EVENT(FSelectionEvent, OnHighlight)
		SLATE_EVENT(FNameEvent, OnPreview)
		SLATE_EVENT(FOnContextMenuOpening, OnContextMenuOpening)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void SetModel(USkeletalMesh* InModel);
	const TArray<FName>& GetSelected() const { return Selected; }
	void ClearSelection() { Tree->ClearSelection(); }
	int32 GetFilteredCount() const;
	void DeselectFiltered();

private:
	friend class FWcBoneHitEditorTest;
	struct FNode
	{
		FName Name;
		bool bVisible = false;
		bool bExpandedBeforeSearch = true;
		TArray<TSharedPtr<FNode>> Children;
	};
	using FItem = TSharedPtr<FNode>;
	void Filter(const FText& Text);
	TSharedRef<ITableRow> MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner);
	TWeakObjectPtr<USkeletalMesh> Model;
	TSharedPtr<STreeView<FItem>> Tree;
	TArray<FItem> Nodes;
	TArray<FItem> Roots;
	TArray<FName> Selected;
	FText Search;
	FSelectionEvent OnHighlight;
	FNameEvent OnPreview;
};
