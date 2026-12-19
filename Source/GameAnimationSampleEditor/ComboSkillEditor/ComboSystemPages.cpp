#include "ComboSystemAssetEditor.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphSchema.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/SInlineEditableTextBlock.h"
#include "Widgets/SBoxPanel.h"

FText FComboSystemAssetEditor::GetPageTitle() const
{
	return ActiveGraph ? FText::FromString(ActiveGraph->PageName) : FText::GetEmpty();
}

void FComboSystemAssetEditor::RefreshPages()
{
	if (!PagesBox || !ActiveGraph) return;
	PagesBox->ClearChildren();
	for (auto* Page : UComboSystemGraph::GetPages(ActiveGraph))
	{
		TWeakObjectPtr<UComboSystemGraph> WeakPage(Page);
		TSharedPtr<SInlineEditableTextBlock> Name;
		auto Row = SNew(SHorizontalBox);
		Row->AddSlot().FillWidth(1)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.ContentPadding(FMargin(6, 4))
			.OnClicked(this, &FComboSystemAssetEditor::OpenPage, WeakPage)
			[
				SAssignNew(Name, SInlineEditableTextBlock)
				.ToolTipText_Lambda([WeakPage] { return WeakPage.IsValid() ? FText::FromString(WeakPage->PageName) : FText::GetEmpty(); })
				.Text_Lambda([WeakPage] { return WeakPage.IsValid() ? FText::FromString(WeakPage->PageName) : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([WeakPage, Editor = SharedThis(this).ToWeakPtr()] {
					const auto Owner = Editor.Pin();
					return Owner && WeakPage.Get() == Owner->ActiveGraph ? FSlateColor(FLinearColor(.18f, .8f, 1.f)) : FSlateColor::UseForeground();
				})
				.OnVerifyTextChanged(this, &FComboSystemAssetEditor::VerifyPageName, WeakPage)
				.OnTextCommitted(this, &FComboSystemAssetEditor::RenamePage, WeakPage)
			]
		];
		Row->AddSlot().AutoWidth()
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
			.Text(FText::FromString(TEXT("改名")))
			.OnClicked_Lambda([Name] { Name->EnterEditingMode(); return FReply::Handled(); })
		];
		if (Page != ComboAsset->ComboGraph)
		{
			Row->AddSlot().AutoWidth()
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.Text(FText::FromString(TEXT("×"))).ToolTipText(FText::FromString(TEXT("删除图表")))
				.OnClicked(this, &FComboSystemAssetEditor::DeletePage, WeakPage)
			];
		}
		PagesBox->AddSlot().AutoHeight()[Row];
	}
}

FReply FComboSystemAssetEditor::OpenPage(TWeakObjectPtr<UComboSystemGraph> Page)
{
	if (Page.IsValid() && UComboSystemGraph::GetPages(ActiveGraph).Contains(Page.Get()))
	{
		GetTabManager()->TryInvokeTab(GraphTabId);
		SwitchPage(Page.Get());
	}
	return FReply::Handled();
}

FReply FComboSystemAssetEditor::AddPage()
{
	auto* Main = CastChecked<UComboSystemGraph>(ComboAsset->ComboGraph);
	const FScopedTransaction Transaction(FText::FromString(TEXT("新建连招图表")));
	Main->Modify();
	auto* NewPage = NewObject<UComboSystemGraph>(ComboAsset, NAME_None, RF_Transactional);
	NewPage->Schema = UComboSystemGraphSchema::StaticClass();
	const auto Pages = UComboSystemGraph::GetPages(Main);
	int32 Index = 1;
	do
	{
		NewPage->PageName = FString::Printf(TEXT("连招图 %d"), Index++);
	}
	while (Pages.ContainsByPredicate([NewPage](const auto* Page) { return Page->PageName == NewPage->PageName; }));
	Main->SubGraphs.Add(NewPage);
	FComboGraphSchemaAction_NewNode Entry;
	Entry.bCreateEntryNode = true;
	Entry.PerformAction(NewPage, nullptr, FVector2D::ZeroVector, false);
	RefreshPages();
	return OpenPage(NewPage);
}

bool FComboSystemAssetEditor::VerifyPageName(const FText& Text, FText& Error, TWeakObjectPtr<UComboSystemGraph> Page) const
{
	const FString Name = Text.ToString().TrimStartAndEnd();
	if (Name.IsEmpty() || Name.Len() > 48)
	{
		Error = FText::FromString(TEXT("图表名称需要 1 到 48 个字符。"));
		return false;
	}
	for (auto* Existing : UComboSystemGraph::GetPages(ActiveGraph))
	{
		if (Existing != Page.Get() && Existing->PageName.Equals(Name, ESearchCase::IgnoreCase))
		{
			Error = FText::FromString(TEXT("图表名称已存在。"));
			return false;
		}
	}
	return true;
}

void FComboSystemAssetEditor::RenamePage(const FText& Text, ETextCommit::Type Commit, TWeakObjectPtr<UComboSystemGraph> Page)
{
	FText Error;
	const FString Name = Text.ToString().TrimStartAndEnd();
	if (Commit == ETextCommit::OnCleared || !Page.IsValid() || Name == Page->PageName || !VerifyPageName(Text, Error, Page)) return;
	const FScopedTransaction Transaction(FText::FromString(TEXT("重命名连招图表")));
	Page->Modify();
	Page->PageName = Name;
	RefreshOutline();
}

FReply FComboSystemAssetEditor::DeletePage(TWeakObjectPtr<UComboSystemGraph> Page)
{
	auto* Main = CastChecked<UComboSystemGraph>(ComboAsset->ComboGraph);
	if (!Page.IsValid() || !Main->SubGraphs.Contains(Page.Get())) return FReply::Handled();
	const FText Prompt = FText::Format(FText::FromString(TEXT("删除图表“{0}”及其中所有节点？其他图表中指向此图的跳转将失效。")), FText::FromString(Page->PageName));
	if (FMessageDialog::Open(EAppMsgType::YesNo, Prompt) != EAppReturnType::Yes) return FReply::Handled();
	const FScopedTransaction Transaction(FText::FromString(TEXT("删除连招图表")));
	Main->Modify();
	if (ActiveGraph == Page.Get()) SwitchPage(Main);
	Main->SubGraphs.Remove(Page.Get());
	SyncAssetDataFromGraph();
	RefreshPages();
	RefreshOutline();
	return FReply::Handled();
}
