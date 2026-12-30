#include "SBoneHitTree.h"

#include "Engine/SkeletalMesh.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

void SBoneHitTree::Construct(const FArguments& Args)
{
	OnHighlight = Args._OnHighlight;
	OnPreview = Args._OnPreview;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4)
		[
			SNew(SSearchBox).HintText(FText::FromString(TEXT("搜索骨骼")))
			.OnTextChanged(this, &SBoneHitTree::Filter)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
		[
			SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Visibility_Lambda([this] { return Roots.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			.Text_Lambda([this] { return FText::FromString(Model.IsValid() ? TEXT("没有匹配的骨骼") : TEXT("请先选择预览模型")); })
		]
		+ SVerticalBox::Slot().FillHeight(1)
		[
			SAssignNew(Tree, STreeView<FItem>)
				.TreeItemsSource(&Roots)
				.SelectionMode(ESelectionMode::Multi)
				.AllowInvisibleItemSelection(true)
				.OnContextMenuOpening(Args._OnContextMenuOpening)
				.OnGenerateRow(this, &SBoneHitTree::MakeRow)
				.OnGetChildren_Lambda([](FItem Item, TArray<FItem>& Out) { Out.Append(Item->Children); })
				.OnSelectionChanged_Lambda([this](FItem, ESelectInfo::Type)
				{
					// Stable skeleton order, independent of Slate's selection set iteration order.
					Selected.Reset();
					for (const auto& Node : Nodes)
					{
						if (Tree->IsItemSelected(Node)) Selected.Add(Node->Name);
					}
					OnHighlight.ExecuteIfBound(Selected);
				})
				.OnMouseButtonDoubleClick_Lambda([this](FItem Item) { OnPreview.ExecuteIfBound(Item->Name); })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 2)
		[
			SNew(SButton).HAlign(HAlign_Center)
			.Visibility_Lambda([this] { return GetFilteredCount() ? EVisibility::Visible : EVisibility::Collapsed; })
			.ToolTipText(FText::FromString(TEXT("隐藏的选中项也参与批量操作。单击将它们移出选择，保留搜索结果中的选中项。")))
			.OnClicked_Lambda([this] { DeselectFiltered(); return FReply::Handled(); })
			[
				SNew(STextBlock).ColorAndOpacity(FLinearColor(1.f, .65f, .22f))
				.Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("取消选中隐藏的 %d 根骨骼"), GetFilteredCount())); })
			]
		]
	];
}

TSharedRef<ITableRow> SBoneHitTree::MakeRow(FItem Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<FItem>, Owner).Padding(FMargin(0, 2))
		.ToolTipText(FText::FromName(Item->Name))
		[SNew(STextBlock).Text(FText::FromName(Item->Name)).OverflowPolicy(ETextOverflowPolicy::Ellipsis).HighlightText_Lambda([this] { return Search; })];
}

void SBoneHitTree::SetModel(USkeletalMesh* InModel)
{
	if (Model.Get() == InModel) return;
	Tree->ClearSelection();
	Model = InModel;
	Nodes.Reset();
	if (InModel)
	{
		const auto& Ref = InModel->GetRefSkeleton();
		for (int32 Index = 0; Index < Ref.GetNum(); ++Index)
		{
			Nodes.Add_GetRef(MakeShared<FNode>())->Name = Ref.GetBoneName(Index);
		}
	}
	Filter(Search);
}

int32 SBoneHitTree::GetFilteredCount() const
{
	int32 Count = 0;
	for (const auto& Item : Tree->GetSelectedItems())
	{
		if (!Item->bVisible) ++Count;
	}
	return Count;
}

void SBoneHitTree::DeselectFiltered()
{
	const auto Hidden = Tree->GetSelectedItems().FilterByPredicate([](const FItem& Item) { return !Item->bVisible; });
	if (!Hidden.IsEmpty()) Tree->SetItemSelection(Hidden, false);
}

void SBoneHitTree::Filter(const FText& Text)
{
	const FString Term = Text.ToString().TrimStartAndEnd();
	if (Search.IsEmpty() && !Term.IsEmpty())
	{
		// 搜索期间自动展开父链。只在首次输入时记住用户的折叠状态。
		for (const auto& Node : Nodes) Node->bExpandedBeforeSearch = Tree->IsItemExpanded(Node);
	}
	Search = FText::FromString(Term);
	Tree->ClearExpandedItems();
	Roots.Reset();
	if (Model.IsValid())
	{
		const auto& Ref = Model->GetRefSkeleton();
		// Keep Slate item identity when filtering so Ctrl-click works across searches.
		for (auto& Node : Nodes)
		{
			Node->Children.Reset();
			Node->bVisible = Term.IsEmpty() || Node->Name.ToString().Contains(Term);
		}
		// Retain ancestors of matching bones, even if their own names do not match.
		for (int32 Index = Nodes.Num() - 1; Index >= 0; --Index)
		{
			if (!Nodes[Index]->bVisible) continue;
			const int32 Parent = Ref.GetParentIndex(Index);
			if (Parent != INDEX_NONE) Nodes[Parent]->bVisible = true;
		}
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			if (!Nodes[Index]->bVisible) continue;
			const int32 Parent = Ref.GetParentIndex(Index);
			(Parent == INDEX_NONE ? Roots : Nodes[Parent]->Children).Add(Nodes[Index]);
			Tree->SetItemExpansion(Nodes[Index], !Term.IsEmpty() || Nodes[Index]->bExpandedBeforeSearch);
		}
	}
	Tree->RequestTreeRefresh();
}
