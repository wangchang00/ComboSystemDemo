#include "SComboFlowPreview.h"
#include "ComboSystemGraph.h"
#include "ComboSystemGraphNode.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphSchema.h"
#include "../SkillEditor/SWcSkillViewport.h"
#include "Animation/AnimMontage.h"
#include "GameAnimationSample/GAS/WcGameplayAbility_PlayMontage.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/AppStyle.h"

#define LOCTEXT_NAMESPACE "ComboFlowPreview"

namespace
{
	const UWcGameplayAbility* PreviewAbility(const UComboSystemGraphNode* Node)
	{
		const auto* Class = Node ? Node->NodeData.AbilityClass.Get() : nullptr;
		return Class && Class->IsChildOf(UWcGameplayAbility::StaticClass()) ? Class->GetDefaultObject<UWcGameplayAbility>() : nullptr;
	}

	bool IsInFlow(const UEdGraphNode* Node)
	{
		if (!IsValid(Node) || !Node->GetGraph()) return false;
		const auto* Page = Cast<UComboSystemGraph>(Node->GetGraph());
		return Page && Page->Nodes.Contains(Node) && UComboSystemGraph::GetPages(Page).Contains(Page);
	}
}

SComboFlowPreview::~SComboFlowPreview()
{
	ClearHighlight();
}

void SComboFlowPreview::ClearHighlight()
{
	if (Current.IsValid())
		if (auto* Page = Cast<UComboSystemGraph>(Current->GetGraph())) Page->PreviewNode.Reset();
	if (Incoming.IsValid())
		if (auto* Page = Cast<UComboSystemGraph>(Incoming->GetGraph())) Page->PreviewEdge.Reset();
}

void SComboFlowPreview::Reset()
{
	ClearHighlight();
	First.Reset();
	Current.Reset();
	Incoming.Reset();
	Branches.Reset();
	Visited.Reset();
	Status.Reset();
	View->PlayComboClip(nullptr, 1.f, NAME_None, false);
}

void SComboFlowPreview::Start(UComboSystemGraphNode* Slot)
{
	if (!IsInFlow(Slot)) { Reset(); return; }
	First = Slot;
	Visited.Reset();
	Play(Slot, nullptr);
}

void SComboFlowPreview::Play(UComboSystemGraphNode* Slot, UComboSystemGraphEdge* Edge)
{
	ClearHighlight();
	Current = Slot;
	Incoming = Edge;
	Visited.Add(Slot->NodeGuid);
	CastChecked<UComboSystemGraph>(Slot->GetGraph())->PreviewNode = Slot;
	if (Edge) CastChecked<UComboSystemGraph>(Edge->GetGraph())->PreviewEdge = Edge;
	BuildBranches();
	const auto* Ability = PreviewAbility(Slot);
	const auto* PlayGA = Cast<UWcGameplayAbility_PlayMontage>(Ability);
	const bool bOk = View->PlayComboClip(Ability ? Ability->PreviewMontage.Get() : nullptr,
		PlayGA ? PlayGA->PlayRate : 1.f, PlayGA ? PlayGA->StartSection : NAME_None, Edge != nullptr);
	Status = bOk ? FString() : TEXT("无法预览此节点");
	if (Edge) OnFollow.ExecuteIfBound(Slot);
}

void SComboFlowPreview::BuildBranches()
{
	Branches.Reset();
	Choice = 0;
	if (!Current.IsValid()) return;
	const auto& Nodes = Current->GetGraph()->Nodes;
	for (UEdGraphNode* Node : Nodes)
	{
		auto* Edge = Cast<UComboSystemGraphEdge>(Node);
		if (!Edge || Edge->SourceNodeGuid != Current->NodeGuid || Edge->TransitionData.Type == EComboTransitionType::Invalid) continue;
		const auto* Dest = Nodes.FindByPredicate([Edge](const UEdGraphNode* N) { return N && N->NodeGuid == Edge->TargetNodeGuid; });
		auto* Target = Dest ? UComboSystemGraphSchema::ResolveTargetSlot(Dest->Get()) : nullptr;
		if (!IsInFlow(Target)) continue;
		const FString Label = FString::Printf(TEXT("%s → %s%s"), *Edge->GetTriggerLabel(), *Target->NodeData.NodeName.ToString(),
			Edge->TransitionData.Conditions.IsEmpty() ? TEXT("") : TEXT("  · 有条件"));
		Branches.Add(FBranch{Edge, Target, Label});
	}
	Branches.StableSort([](const FBranch& A, const FBranch& B) { return A.Edge->TransitionData.Priority > B.Edge->TransitionData.Priority; });
	const FGuid Preferred = Choices.FindRef(Current->NodeGuid);
	for (int32 Index = 0; Index < Branches.Num(); ++Index)
		if (Branches[Index].Edge->NodeGuid == Preferred) Choice = Index;
}

void SComboFlowPreview::OpenTransition()
{
	View->EndTransition();
	Status.Reset();
	if (!Branches.IsValidIndex(Choice) || !Branches[Choice].Edge.IsValid()) return;
	const auto& Branch = Branches[Choice];
	const auto* GA = PreviewAbility(Branch.Target.Get());
	const auto* PlayGA = Cast<UWcGameplayAbility_PlayMontage>(GA);
	PreviewEdgeId = Branch.Edge->NodeGuid;
	const auto Settings = Timings.FindRef(PreviewEdgeId);
	if (!GA || !View->BeginTransition(GA->PreviewMontage.Get(), PlayGA ? PlayGA->PlayRate : 1.f,
		PlayGA ? PlayGA->StartSection : NAME_None, Settings.Cut, Settings.Blend, bLoopTransition))
	{
		Status = TEXT("无法混合，请检查下一招的蒙太奇、骨架兼容性、起始段和倍率");
	}
}

void SComboFlowPreview::Refresh()
{
	if (!IsInFlow(Current.Get())) { Reset(); return; }
	const auto* GA = PreviewAbility(Current.Get());
	if ((GA ? GA->PreviewMontage.Get() : nullptr) != View->GetMontage()) Start(Current.Get());
	else
	{
		BuildBranches();
		if (View->GetTransition())
		{
			if (!Branches.IsValidIndex(Choice) || Branches[Choice].Edge->NodeGuid != PreviewEdgeId)
				View->EndTransition();
			else if (const auto* Target = PreviewAbility(Branches[Choice].Target.Get());
				!Target || Target->PreviewMontage.Get() != View->GetTransition()->Target.Get())
				OpenTransition();
		}
	}
}

void SComboFlowPreview::OnFinished()
{
	if (bChain) Advance(false);
}

void SComboFlowPreview::Advance(bool bManual)
{
	if (!IsInFlow(Current.Get())) { Reset(); return; }
	BuildBranches();
	if (!Branches.IsValidIndex(Choice)) { Status = TEXT("连招结束"); return; }
	const FBranch Next = Branches[Choice];
	if (!bManual && Visited.Contains(Next.Target->NodeGuid))
	{
		Status = TEXT("遇到循环，可手动接招");
		return;
	}
	Play(Next.Target.Get(), Next.Edge.Get());
}

TSharedRef<SWidget> SComboFlowPreview::BranchMenu()
{
	BuildBranches();
	FMenuBuilder Menu(true, nullptr);
	for (const auto& Branch : Branches)
	{
		const auto* Edge = Branch.Edge.Get();
		Menu.AddMenuEntry(FText::FromString(Branch.Label), FText::FromString(FString::Printf(TEXT("优先级 %d  %s"),
			Edge->TransitionData.Priority, *Edge->GetConditionLabel())), FSlateIcon(),
			FUIAction(FExecuteAction::CreateSPLambda(this, [this, From = Current, Id = Edge->NodeGuid]
			{
				if (From.IsValid() && From == Current)
				{
					Choices.Add(From->NodeGuid, Id);
					BuildBranches();
					Status.Reset();
					if (View->GetTransition()) OpenTransition();
				}
			})));
	}
	return Menu.MakeWidget();
}

void SComboFlowPreview::Construct(const FArguments& Args)
{
	OnFollow = Args._OnFollow;
	View = SNew(SWcSkillViewport)
		.ComboTitle_Lambda([Weak = SharedThis(this).ToWeakPtr()]()
		{
			const auto Self = Weak.Pin();
			if (!Self || !Self->Current.IsValid()) return LOCTEXT("Select", "单击技能节点预览");
			return FText::FromName(Self->Current->NodeData.NodeName);
		});
	View->OnClipEnded.BindSP(this, &SComboFlowPreview::OnFinished);
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().FillHeight(1)[View.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Margin(FMargin(4, 2)).ColorAndOpacity(FLinearColor(1.f, 0.72f, 0.28f))
				.Visibility_Lambda([this] { return Status.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.Text_Lambda([this] { return FText::FromString(Status); })
			]
			+ SVerticalBox::Slot().AutoHeight()[MakeTransitionPanel()]
			+ SVerticalBox::Slot().AutoHeight().Padding(3, 5)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).ButtonStyle(FAppStyle::Get(), "Animation.PlayControlsButton").ContentPadding(2)
					.ToolTipText_Lambda([this] { return View->IsPlaying() ? LOCTEXT("Pause", "暂停") : LOCTEXT("Play", "播放"); })
					.IsEnabled_Lambda([this] { return View->CanPlay(); })
					.OnClicked_Lambda([this] { Status.Reset(); return View->TogglePlayback(); })
					[SNew(SImage).Image_Lambda([this] { return FAppStyle::GetBrush(View->IsPlaying() ? "Animation.Pause" : "Animation.Forward"); })]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).ButtonStyle(FAppStyle::Get(), "Animation.PlayControlsButton").ContentPadding(2)
					.IsEnabled_Lambda([this] { return IsInFlow(First.Get()); })
					.ToolTipText(LOCTEXT("RestartTip", "重播当前衔接区间或从连招首招重播"))
					.OnClicked_Lambda([this]
					{
						if (const auto* Pair = View->GetTransition())
						{
							View->SeekTransition(Pair->Begin(), true);
							return FReply::Handled();
						}
						if (IsInFlow(First.Get()))
						{
							const bool bChanged = Current != First;
							Start(First.Get());
							if (bChanged) OnFollow.ExecuteIfBound(First.Get());
						}
						return FReply::Handled();
					})
					[SNew(SImage).Image(FAppStyle::GetBrush("Animation.Backward_End"))]
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(4, 0)
				[
					SNew(SSlider).IsEnabled_Lambda([this] { return View->CanPlay(); })
					.Value_Lambda([this]
					{
						if (const auto* Pair = View->GetTransition()) return Pair->Time / Pair->Total();
						const float Span = View->Duration() - View->GetClipStart();
						return Span > 0.f ? (View->GetPosition() - View->GetClipStart()) / Span : 0.f;
					})
					.OnValueChanged_Lambda([this](float Value)
					{
						if (const auto* Pair = View->GetTransition()) View->SeekTransition(Value * Pair->Total(), false);
						else View->ScrubTo(FMath::Lerp(View->GetClipStart(), View->Duration(), Value));
						Status.Reset();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(STextBlock).Text_Lambda([this]
				{
					const auto* Pair = View->GetTransition();
					return FText::FromString(FString::Printf(TEXT("%.2f / %.2f s"), Pair ? Pair->Time : View->GetPosition(), Pair ? Pair->Total() : View->Duration()));
				})]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(3, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SCheckBox).IsEnabled_Lambda([this] { return !View->GetTransition(); })
						.IsChecked_Lambda([this] { return !View->GetTransition() && bChain ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
					{
						bChain = State == ECheckBoxState::Checked;
						if (bChain && View->CanPlay() && View->GetPosition() >= View->Duration()) Advance(false);
					})
					.ToolTipText(LOCTEXT("Tip", "播完当前动画后按所选分支衔接，默认优先级最高。仅预演动画，不执行输入与条件判断。"))
					[SNew(STextBlock).Text(LOCTEXT("Chain", "连续播放"))]
				]
				+ SHorizontalBox::Slot().FillWidth(1).Padding(6, 0)
				[
					SNew(SComboButton).IsEnabled_Lambda([this] { return !Branches.IsEmpty(); })
					.ToolTipText_Lambda([this] { return Branches.IsValidIndex(Choice) ? FText::FromString(Branches[Choice].Label) : FText::GetEmpty(); })
					.OnGetMenuContent(this, &SComboFlowPreview::BranchMenu)
					.ButtonContent()
					[
						SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.Text_Lambda([this]
							{
								if (!Branches.IsValidIndex(Choice) || !Branches[Choice].Target.IsValid()) return LOCTEXT("None", "无后续分支");
								return FText::Format(LOCTEXT("Branch", "下一招  ·  {0}"), FText::FromName(Branches[Choice].Target->NodeData.NodeName));
							})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
				[
					SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
					.IsEnabled_Lambda([this] { return View->CanPlay() && !Branches.IsEmpty(); })
					.IsChecked_Lambda([this] { return View->GetTransition() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
					{
						if (State == ECheckBoxState::Checked) OpenTransition();
						else View->EndTransition();
					})
					.ToolTipText(LOCTEXT("TransitionTip", "预演当前招式与所选下一招。按连线暂存参数，不修改运行时配置。"))
					[SNew(STextBlock).Text(LOCTEXT("Transition", "衔接预览"))]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Visibility_Lambda([this] { return View->GetTransition() ? EVisibility::Collapsed : EVisibility::Visible; })
					.ButtonStyle(FAppStyle::Get(), "PrimaryButton").ContentPadding(FMargin(8, 3)).Text(LOCTEXT("Next", "立即接招"))
					.ToolTipText(LOCTEXT("NextTip", "从当前姿势的根位移位置开始下一招，可暂停拖动后使用。"))
					.IsEnabled_Lambda([this] { return View->CanPlay() && !Branches.IsEmpty(); })
					.OnClicked_Lambda([this] { Advance(true); return FReply::Handled(); })
				]
			]
		]
	];
}

#undef LOCTEXT_NAMESPACE
