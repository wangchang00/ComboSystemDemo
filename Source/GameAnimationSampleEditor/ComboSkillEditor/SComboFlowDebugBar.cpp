#include "SComboFlowDebugBar.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "Editor.h"
#include "Engine/World.h"
#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"
#include "GameFramework/Actor.h"
#include "GraphEditor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Styling/AppStyle.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const FLinearColor LiveColor(0.13f, 0.95f, 0.61f);
	const FLinearColor MutedColor(0.6f, 0.68f, 0.77f);
	const FLinearColor WarningColor(1.f, 0.56f, 0.2f);

	FText TargetLabel(UComboSystemComponent* Component)
	{
		if (!Component || !IsValid(Component->GetOwner()) || !Component->GetWorld())
		{
			return FText::FromString(TEXT("调试对象"));
		}
		return FText::FromString(FString::Printf(TEXT("%s  /  %s  /  %s"), *Component->GetWorld()->GetName(),
			*Component->GetOwner()->GetActorNameOrLabel(), *Component->GetName()));
	}

	FText DescribeEvent(const FComboDebugEvent& Event)
	{
		const auto& Info = Event.Detail;
		FString Action;
		switch (Event.Trigger)
		{
		case EComboDebugTrigger::Input: Action = Info.Tag.ToString(); break;
		case EComboDebugTrigger::Auto: Action = TEXT("自动"); break;
		case EComboDebugTrigger::Direct: Action = TEXT("直接激活"); break;
		case EComboDebugTrigger::End: Action = TEXT("返回起点"); break;
		}
		if (Event.bRootFallback) Action += TEXT(" · 起点回退");
		FString Path = Info.From == TEXT("root") ? TEXT("起点") : Info.From.ToString();
		if (!Info.Target.IsNone()) Path += TEXT(" → ") + Info.Target.ToString();
		return FText::FromString(FString::Printf(TEXT("%.2f s    %s    %s    %s"), Event.Time, *Path, *Action, Info.Result));
	}
}

void SComboFlowDebugBar::SetPage(UComboSystemGraph* InGraph, TSharedPtr<SGraphEditor> InEditor)
{
	if (Graph.IsValid()) Graph->UpdateDebugView(nullptr);
	Graph = InGraph;
	Editor = InEditor;
	Graph->UpdateDebugView(Target.Get());
}

void SComboFlowDebugBar::Construct(const FArguments& Args)
{
	OnLocate = Args._OnLocate;
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(8, 5))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).MaxDesiredWidth(146)
					[
						SNew(SComboButton)
						.OnGetMenuContent(this, &SComboFlowDebugBar::TargetMenu)
						.IsEnabled_Lambda([] { return GEditor && GEditor->PlayWorld; })
						.ToolTipText_Lambda([this] { return TargetLabel(Target.Get()); })
						.ButtonContent()
						[
							SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Text_Lambda([this] {
								const auto* C = Target.Get();
								return C && IsValid(C->GetOwner()) ? FText::FromString(C->GetOwner()->GetActorNameOrLabel()) : TargetLabel(nullptr);
							})
						]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(10, 0)
				[
					SNew(STextBlock).Text(this, &SComboFlowDebugBar::GetStatus)
					.ToolTipText(this, &SComboFlowDebugBar::GetStatus)
					.ColorAndOpacity_Lambda([this] { return FSlateColor(Target.IsValid() ? LiveColor : MutedColor); })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
				[
					SNew(SButton).Text(FText::FromString(TEXT("定位当前")))
					.IsEnabled_Lambda([this] { return Graph.IsValid() && !Graph->ActiveSlot.IsNone() && Graph->ActiveSlot != TEXT("root"); })
					.OnClicked(this, &SComboFlowDebugBar::Locate)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
				[
					SNew(SComboButton).OnGetMenuContent(this, &SComboFlowDebugBar::HistoryMenu)
					.IsEnabled_Lambda([this] { return Target.IsValid() && !Target->GetDebugHistory().IsEmpty(); })
					.ToolTipText(FText::FromString(TEXT("打开时截取最近 30 条记录，最新在上")))
					.ButtonContent()[ SNew(STextBlock).Text(FText::FromString(TEXT("流转记录"))) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
				[
					SNew(SButton).Text(FText::FromString(TEXT("全图")))
					.OnClicked_Lambda([this] {
						if (auto View = Editor.Pin()) View->ZoomToFit(false);
						return FReply::Handled();
					})
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Margin(FMargin(3, 5, 0, 0)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Visibility_Lambda([this] { return Target.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
				.ColorAndOpacity_Lambda([this] {
					return FSlateColor(Target.IsValid() && !Target->GetDebugHistory().IsEmpty() &&
						!Target->GetDebugHistory().Last().bSucceeded ? WarningColor : MutedColor);
				})
				.Text_Lambda([this] {
					return Target.IsValid() && !Target->GetDebugHistory().IsEmpty() ? DescribeEvent(Target->GetDebugHistory().Last())
						: FText::FromString(TEXT("等待流转"));
				})
			]
		]
	];
}

SComboFlowDebugBar::~SComboFlowDebugBar()
{
	if (Graph.IsValid()) Graph->UpdateDebugView(nullptr);
}

TArray<UComboSystemComponent*> SComboFlowDebugBar::GetTargets() const
{
	TArray<UComboSystemComponent*> Result;
	if (!Graph.IsValid() || !GEditor || !GEditor->PlayWorld) return Result;
	for (TObjectIterator<UComboSystemComponent> It; It; ++It)
	{
		if (It->ComboAsset == Graph->GetOuter() && It->HasBegunPlay() && IsValid(It->GetOwner())
			&& It->GetWorld() && It->GetWorld()->WorldType == EWorldType::PIE)
		{
			Result.Add(*It);
		}
	}
	return Result;
}

void SComboFlowDebugBar::Tick(const FGeometry& Geometry, double Now, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, Now, DeltaTime);
	if (!Graph.IsValid()) return;
	if (!GEditor || !GEditor->PlayWorld)
	{
		Target.Reset();
		NextSearch = 0;
	}
	else
	{
		if (Target.IsValid() && (!Target->HasBegunPlay() || Target->ComboAsset != Graph->GetOuter())) Target.Reset();
		if (!Target.IsValid() && Now >= NextSearch)
		{
			const auto Targets = GetTargets();
			if (!Targets.IsEmpty()) Target = Targets[0];
			NextSearch = Now + 0.5;
		}
	}
	Graph->UpdateDebugView(Target.Get());
}

FText SComboFlowDebugBar::GetStatus() const
{
	auto* C = Target.Get();
	if (!C) return FText::FromString(GEditor && GEditor->PlayWorld ? TEXT("未找到使用此资产的角色") : TEXT("启动 PIE 后自动连接"));
	const auto Node = C->GetCurrentActiveComboNodePtr();
	if (!Node) return FText::FromString(TEXT("没有当前节点，请检查起点"));
	if (Node.Get() == C->GetDebugRootNode()) return FText::FromString(TEXT("起点   等待输入"));
	const TCHAR* Window = !Node->StaticData.bEnableBlockWindow ? TEXT("不限") :
		(C->GetDebugBlockInputs().IsEmpty() ? TEXT("关闭") : TEXT("开放"));
	return FText::FromString(FString::Printf(TEXT("%s   第%d段   %.2fs   打断%s"),
		*Node->StaticData.NodeName.ToString(), C->GetComboCount(), C->GetComboNodeElapsedTime(), Window));
}

TSharedRef<SWidget> SComboFlowDebugBar::TargetMenu()
{
	FMenuBuilder Menu(true, nullptr);
	for (auto* C : GetTargets())
	{
		const TWeakObjectPtr<UComboSystemComponent> Item(C);
		Menu.AddMenuEntry(TargetLabel(C), FText::GetEmpty(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item] { Target = Item; })));
	}
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SComboFlowDebugBar::HistoryMenu()
{
	auto Rows = SNew(SScrollBox);
	if (Target.IsValid())
	{
		const auto& History = Target->GetDebugHistory();
		for (int32 Index = History.Num() - 1; Index >= 0; --Index)
		{
			const auto& Event = History[Index];
			Rows->AddSlot().Padding(10, 5)
			[
				SNew(STextBlock).Text(DescribeEvent(Event))
				.ColorAndOpacity(Event.bSucceeded ? LiveColor : WarningColor)
			];
		}
	}
	return SNew(SBox).MaxDesiredHeight(360)[Rows];
}

FReply SComboFlowDebugBar::Locate()
{
	const auto View = Editor.Pin();
	if (View && Graph.IsValid())
	{
		for (UEdGraphNode* Node : UComboSystemGraph::GetFlowNodes(Graph.Get()))
		{
			auto* Slot = Cast<UComboSystemGraphNode>(Node);
			if (Slot && !Slot->IsA<UComboSystemGraphEntryNode>() && !Slot->IsA<UComboSystemGraphJumpNode>()
				&& Slot->NodeData.NodeName == Graph->ActiveSlot)
			{
				if (OnLocate.IsBound()) return OnLocate.Execute(Slot);
				View->JumpToNode(Slot, false, false);
				break;
			}
		}
	}
	return FReply::Handled();
}
