#include "ComboSystemGraphNodeFactory.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphNode.h"
#include "GraphEditorSettings.h"
#include "SGraphPanel.h"
#include "SCommentBubble.h"
#include "SGraphPin.h"
#include "Styling/AppStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/SInlineEditableTextBlock.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	void GetUsableTransitionAlphaRange(const FVector2D& Start, const FVector2D& End, const FVector2D& Tangent,
		float CardWidth, float& MinAlpha, float& MaxAlpha)
	{
		constexpr int32 SegmentCount = 128;
		float ArcLength = 0.0f;
		FVector2D PreviousPoint = Start;
		float CumulativeLengths[SegmentCount + 1] = {};
		for (int32 Segment = 1; Segment <= SegmentCount; ++Segment)
		{
			const float Alpha = static_cast<float>(Segment) / SegmentCount;
			const FVector2D Point = FMath::CubicInterp(Start, Tangent, End, Tangent, Alpha);
			ArcLength += FVector2D::Distance(PreviousPoint, Point);
			CumulativeLengths[Segment] = ArcLength;
			PreviousPoint = Point;
		}

		if (ArcLength <= KINDA_SMALL_NUMBER)
		{
			MinAlpha = MaxAlpha = 0.5f;
			return;
		}

		// Keep the card away from both pins while still allowing it to travel along most of long wires.
		const float EndClearance = FMath::Min(FMath::Max(20.0f, CardWidth * 0.35f), ArcLength * 0.4f);
		auto AlphaAtDistance = [ArcLength, &CumulativeLengths](float Distance)
		{
			for (int32 Segment = 1; Segment <= SegmentCount; ++Segment)
			{
				if (CumulativeLengths[Segment] >= Distance)
				{
					const float PreviousLength = CumulativeLengths[Segment - 1];
					const float SegmentLength = CumulativeLengths[Segment] - PreviousLength;
					const float SegmentFraction = SegmentLength > KINDA_SMALL_NUMBER
						? (Distance - PreviousLength) / SegmentLength : 0.0f;
					return (Segment - 1 + SegmentFraction) / SegmentCount;
				}
			}
			return 1.0f;
		};

		MinAlpha = AlphaAtDistance(EndClearance);
		MaxAlpha = AlphaAtDistance(ArcLength - EndClearance);
	}

	class SComboSystemGraphPin : public SGraphPin
	{
	public:
		SLATE_BEGIN_ARGS(SComboSystemGraphPin) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, UEdGraphPin* Pin, bool bCompact)
		{
			SGraphPin::FArguments PinArgs;
			if (bCompact) PinArgs.SideToSideMargin(2.f);
			SGraphPin::Construct(PinArgs, Pin);
		}

	protected:
		virtual FSlateColor GetPinColor() const override
		{
			if (IsHovered())
			{
				return FLinearColor(1.0f, 0.9f, 0.45f);
			}

			return GetPinObj() && GetPinObj()->Direction == EGPD_Output
				? FLinearColor(1.0f, 0.68f, 0.18f)
				: FLinearColor(0.28f, 0.78f, 1.0f);
		}
	};
}

void SComboSystemGraphNode::Construct(const FArguments& InArgs, UEdGraphNode* InNode)
{
	GraphNode = InNode;
	UpdateGraphNode();
}

bool SComboSystemGraphNode::IsSkillNode() const
{
	return GraphNode->IsA<UComboSystemGraphNode>() && !GraphNode->IsA<UComboSystemGraphEntryNode>()
		&& !GraphNode->IsA<UComboSystemGraphJumpNode>();
}

void SComboSystemGraphNode::UpdateGraphNode()
{
	InputPins.Reset();
	OutputPins.Reset();
	LeftNodeBox.Reset();
	RightNodeBox.Reset();
	const bool bSkill = IsSkillNode();
	const bool bEdge = GraphNode->IsA<UComboSystemGraphEdge>();
	static const FSlateRoundedBoxBrush Card(FLinearColor::White, 6.0f);
	static const FSlateRoundedBoxBrush Chip(FLinearColor::White, 7.0f);

	GetOrAddSlot(ENodeZone::Center)
	.HAlign(HAlign_Fill)
	.VAlign(VAlign_Fill)
	[
		SNew(SBorder)
		.BorderImage(bEdge ? &Chip : &Card)
		.BorderBackgroundColor(this, &SComboSystemGraphNode::GetCardBorderColor)
		.ToolTipText(this, &SComboSystemGraphNode::GetSummary)
		.Padding(1.5f)
		[
			SNew(SBorder)
			.BorderImage(bEdge ? &Chip : &Card)
			.BorderBackgroundColor(this, &SComboSystemGraphNode::GetHeaderColor)
			.Padding(bEdge ? FMargin(10, 4) : bSkill ? FMargin(2, 3) : FMargin(2, 5))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SAssignNew(LeftNodeBox, SVerticalBox) ]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(bEdge ? 0.f : bSkill ? 3.f : 6.f, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
						[
							SAssignNew(InlineEditableText, SInlineEditableTextBlock)
							.Style(FAppStyle::Get(), "Graph.Node.NodeTitleInlineEditableText")
							.Text(this, &SComboSystemGraphNode::GetLabel)
							.OnVerifyTextChanged(this, &SComboSystemGraphNode::VerifyTitleText)
							.OnTextCommitted(this, &SComboSystemGraphNode::CommitTitleText)
							.IsReadOnly(this, &SComboSystemGraphNode::IsTitleReadOnly)
							.IsSelected(this, &SComboSystemGraphNode::IsTitleSelected)
							.ColorAndOpacity(FLinearColor::White)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Visibility(bSkill ? EVisibility::Visible : EVisibility::Collapsed)
							.Margin(FMargin(5, 0, 3, 0))
							.Font(FAppStyle::GetFontStyle("SmallFont"))
							.ColorAndOpacity_Lambda([this] { return FSlateColor(IsLive() ? FLinearColor(0.3f, 1.f, 0.68f) : FLinearColor(0.45f, 0.74f, 0.9f)); })
							.Text_Lambda([this] { return FText::FromString(IsLive() ? TEXT("当前") : TEXT("技能")); })
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SButton)
							.Visibility(bSkill ? EVisibility::Visible : EVisibility::Collapsed)
							.IsEnabled(this, &SComboSystemGraphNode::IsNodeEditable)
							.ButtonStyle(FAppStyle::Get(), "SimpleButton")
							.ContentPadding(FMargin(0, 1))
							.ToolTipText(FText::FromString(TEXT("在右侧添加一个过渡出口，拖动黄色引脚连接下一招。")))
							.OnClicked_Lambda([this] {
								if (auto* Slot = Cast<UComboSystemGraphNode>(GraphNode)) Slot->AddOutputPin();
								return FReply::Handled();
							})
							[
								SNew(SImage).Image(FAppStyle::GetBrush("Icons.PlusCircle"))
								.ColorAndOpacity(FLinearColor(0.24f, 0.86f, 0.68f))
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).MinDesiredWidth(bSkill ? 96 : 104).MaxDesiredWidth(bSkill ? 132 : 200)
						.Visibility(bSkill || bEdge ? EVisibility::Visible : EVisibility::Collapsed)
						[
							SNew(STextBlock).Text(this, &SComboSystemGraphNode::GetAbilityText)
							.WrapTextAt(bEdge ? 192.f : 0.f)
							.OverflowPolicy(bSkill ? ETextOverflowPolicy::MiddleEllipsis : ETextOverflowPolicy::Ellipsis)
							.Margin(FMargin(0, bSkill ? 1 : 3, 0, 1))
							.Font(FAppStyle::GetFontStyle(bSkill ? "SmallFont" : "Graph.Node.PinName"))
							.ColorAndOpacity(FLinearColor(0.68f, 0.78f, 0.86f))
						]
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[ SAssignNew(RightNodeBox, SVerticalBox) ]
			]
		]
	];
	if (GraphNode->SupportsCommentBubble())
	{
		auto Bubble = SNew(SCommentBubble)
			.GraphNode(GraphNode)
			.Text(this, &SComboSystemGraphNode::GetNodeComment)
			.OnTextCommitted(this, &SComboSystemGraphNode::OnCommentTextCommitted)
			.OnToggled(this, &SComboSystemGraphNode::OnCommentBubbleToggled)
			.ColorAndOpacity(GetDefault<UGraphEditorSettings>()->DefaultCommentNodeTitleColor)
			.AllowPinning(true).EnableTitleBarBubble(true).EnableBubbleCtrls(true)
			.GraphLOD(this, &SComboSystemGraphNode::GetCurrentLOD)
			.IsGraphNodeHovered(this, &SComboSystemGraphNode::IsHovered);
		GetOrAddSlot(ENodeZone::TopCenter)
			.SlotOffset2f(TAttribute<FVector2f>(&Bubble.Get(), &SCommentBubble::GetOffset2f))
			.SlotSize2f(TAttribute<FVector2f>(&Bubble.Get(), &SCommentBubble::GetSize2f))
			.AllowScaling(TAttribute<bool>(&Bubble.Get(), &SCommentBubble::IsScalingAllowed))
			.VAlign(VAlign_Top)[Bubble];
	}
	CreatePinWidgets();
}

void SComboSystemGraphNode::AddPin(const TSharedRef<SGraphPin>& PinToAdd)
{
	if (!IsSkillNode() || PinToAdd->GetDirection() != EGPD_Output)
	{
		SGraphNode::AddPin(PinToAdd);
		return;
	}

	const FName PinName = PinToAdd->GetPinObj()->PinName;
	UComboSystemGraphNode* SlotNode = CastChecked<UComboSystemGraphNode>(GraphNode);
	const FText Label = SlotNode->GetOutputPinLabel(PinName);
	PinToAdd->SetOwner(SharedThis(this));
	PinToAdd->SetToolTipText(FText::Format(NSLOCTEXT("ComboSystemGraph", "DragOutput", "从{0}拖出连线，连接下一招。"), Label));
	OutputPins.Add(PinToAdd);
	RightNodeBox->AddSlot().AutoHeight().HAlign(HAlign_Right)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton)
			.ButtonStyle(FAppStyle::Get(), "SimpleButton")
			// Keep pin anchors fixed when the edit controls appear.
			.Visibility_Lambda([this] {
				return IsHovered() || IsSelectedExclusively() ? EVisibility::Visible : EVisibility::Hidden;
			})
			.IsEnabled(this, &SComboSystemGraphNode::IsNodeEditable)
			.ContentPadding(FMargin(0, 1))
			.ToolTipText(FText::Format(NSLOCTEXT("ComboSystemGraph", "RemoveOutputTip", "删除{0}及其关联过渡"), Label))
			.OnClicked_Lambda([WeakNode = TWeakObjectPtr<UComboSystemGraphNode>(SlotNode), PinName]
			{
				if (UComboSystemGraphNode* Node = WeakNode.Get()) Node->RemoveOutputPin(PinName);
				return FReply::Handled();
			})
			[
				SNew(SImage).Image(FAppStyle::GetBrush("Icons.MinusCircle"))
				.ColorAndOpacity(FLinearColor(1.f, 0.36f, 0.3f))
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2, 0, 0, 0)
		[
			SNew(STextBlock).Text(FText::AsNumber(OutputPins.Num())).ToolTipText(Label)
			.Font(FAppStyle::GetFontStyle("SmallFont"))
			.ColorAndOpacity(FLinearColor(1.f, 0.78f, 0.4f))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		.Padding(GetDefault<UGraphEditorSettings>()->GetOutputPinPadding())
		[ PinToAdd ]
	];
}

TSharedPtr<SGraphPin> SComboSystemGraphNode::CreatePinWidget(UEdGraphPin* Pin) const
{
	TSharedRef<SComboSystemGraphPin> PinWidget = SNew(SComboSystemGraphPin, Pin, IsSkillNode());
	PinWidget->SetShowLabel(false);
	PinWidget->SetToolTipText(FText::FromName(Pin->PinName));
	return PinWidget;
}

bool SComboSystemGraphNode::ShouldAllowCulling() const
{
	// 先按旧位置裁掉边会跳过二次布局。相连节点也需要提供真实引脚尺寸，
	// 否则 SGraphPanel 在屏外会用零尺寸引脚替代，导致曲线突然改变。
	if (RequiresSecondPassLayout()) return false;
	if (GraphNode)
	{
		for (const UEdGraphPin* Pin : GraphNode->Pins)
			if (Pin && !Pin->LinkedTo.IsEmpty()) return false;
	}
	return SGraphNode::ShouldAllowCulling();
}

bool SComboSystemGraphNode::GetPinAnchor(const TSharedRef<SGraphPin>& Pin, FVector2D& Anchor) const
{
	// 在节点局部空间重新排布，避免混用不同帧的节点和引脚屏幕坐标。
	const FGeometry Root = FGeometry::MakeRoot(GetDesiredSize(), FSlateLayoutTransform());
	const TSet<TSharedRef<SWidget>> Pins{Pin};
	TMap<TSharedRef<SWidget>, FArrangedWidget> Arranged;
	FindChildGeometries(Root, Pins, Arranged);
	const auto* Child = Arranged.Find(Pin);
	if (!Child || Child->Geometry.GetLocalSize().IsNearlyZero()) return false;
	const auto Size = Child->Geometry.GetLocalSize();
	Anchor = FVector2D(GetPosition2f()) + FVector2D(Child->Geometry.LocalToAbsolute(
		FVector2f(Pin->GetDirection() == EGPD_Output ? Size.X : 0.f, Size.Y * 0.5f)));
	return true;
}

bool SComboSystemGraphNode::GetTransitionSpline(FVector2D& Start, FVector2D& End, FVector2D& Tangent) const
{
	const UComboSystemGraphEdge* Edge = Cast<UComboSystemGraphEdge>(GraphNode);
	const TSharedPtr<SGraphPanel> Panel = GetOwnerPanel();
	if (!Edge || !Panel.IsValid())
	{
		return false;
	}

	const TSharedPtr<SGraphNode> Source = Panel->GetNodeWidgetFromGuid(Edge->SourceNodeGuid);
	const TSharedPtr<SGraphNode> Target = Panel->GetNodeWidgetFromGuid(Edge->TargetNodeGuid);
	if (!Source || !Target || Source->GetType() != GetType() || Target->GetType() != GetType())
	{
		return false;
	}
	UEdGraphPin* SourcePin = Source->GetNodeObj()->FindPin(Edge->SourcePinName, EGPD_Output);
	UEdGraphPin* TargetPin = Target->GetNodeObj()->FindPin(Edge->TargetPinName, EGPD_Input);
	if (!SourcePin || !TargetPin) return false;
	const TSharedPtr<SGraphPin> SourceWidget = Source->FindWidgetForPin(SourcePin);
	const TSharedPtr<SGraphPin> TargetWidget = Target->FindWidgetForPin(TargetPin);
	if (!SourceWidget.IsValid() || !TargetWidget.IsValid())
	{
		return false;
	}

	if (!StaticCastSharedPtr<SComboSystemGraphNode>(Source)->GetPinAnchor(SourceWidget.ToSharedRef(), Start) ||
		!StaticCastSharedPtr<SComboSystemGraphNode>(Target)->GetPinAnchor(TargetWidget.ToSharedRef(), End))
	{
		return false;
	}
	// 与 FConnectionDrawingPolicy 一致，4 像素修正和切线限幅在绘制空间计算。
	const float Scale = FMath::Max(KINDA_SMALL_NUMBER, Panel->GetZoomAmount() * Panel->GetCachedGeometry().GetAccumulatedLayoutTransform().GetScale());
	const FVector2D ArrowRadius = FAppStyle::GetBrush("Graph.Arrow")->ImageSize * 0.5f;
	Start.X -= 4.f / Scale;
	End.X += 4.f / Scale - ArrowRadius.X;
	Tangent = FVector2D(GetDefault<UGraphEditorSettings>()->ComputeSplineTangent(Start * Scale, End * Scale)) / Scale;
	return true;
}

bool SComboSystemGraphNode::RequiresSecondPassLayout() const
{
	return Cast<UComboSystemGraphEdge>(GraphNode) != nullptr;
}

void SComboSystemGraphNode::PerformSecondPassLayout(const TMap<UObject*, TSharedRef<SNode>>& InNodeToWidgetLookup) const
{
	UComboSystemGraphEdge* Edge = Cast<UComboSystemGraphEdge>(GraphNode);
	FVector2D Start, End, Tangent;
	if (Edge && GetTransitionSpline(Start, End, Tangent))
	{
		float MinAlpha = 0.0f;
		float MaxAlpha = 1.0f;
		GetUsableTransitionAlphaRange(Start, End, Tangent, GetDesiredSize().X, MinAlpha, MaxAlpha);
		const FVector2D Position = FMath::CubicInterp(Start, Tangent, End, Tangent,
			FMath::Clamp(Edge->EdgeAlpha, MinAlpha, MaxAlpha)) - GetDesiredSize() * 0.5f;
		Edge->NodePosX = FMath::RoundToInt(Position.X);
		Edge->NodePosY = FMath::RoundToInt(Position.Y);
	}
}

void SComboSystemGraphNode::MoveTo(const FVector2f& NewPosition, FNodeSet& NodeFilter, bool bMarkDirty)
{
	UComboSystemGraphEdge* Edge = Cast<UComboSystemGraphEdge>(GraphNode);
	if (!Edge)
	{
		SGraphNode::MoveTo(NewPosition, NodeFilter, bMarkDirty);
		return;
	}
	if (NodeFilter.Contains(SharedThis(this)))
	{
		return;
	}
	NodeFilter.Add(SharedThis(this));
	FVector2D Start, End, Tangent;
	if (!GetTransitionSpline(Start, End, Tangent))
	{
		return;
	}

	const FVector2D DragCenter = FVector2D(NewPosition) + GetDesiredSize() * 0.5f;
	float MinAlpha = 0.0f;
	float MaxAlpha = 1.0f;
	GetUsableTransitionAlphaRange(Start, End, Tangent, GetDesiredSize().X, MinAlpha, MaxAlpha);
	float BestDistance = MAX_flt;
	float BestAlpha = FMath::Clamp(Edge->EdgeAlpha, MinAlpha, MaxAlpha);
	FVector2D PreviousPoint = FMath::CubicInterp(Start, Tangent, End, Tangent, MinAlpha);
	constexpr int32 SegmentCount = 128;
	for (int32 Segment = 1; Segment <= SegmentCount; ++Segment)
	{
		const float Alpha = FMath::Lerp(MinAlpha, MaxAlpha, static_cast<float>(Segment) / SegmentCount);
		const FVector2D Point = FMath::CubicInterp(Start, Tangent, End, Tangent, Alpha);
		const FVector2D Delta = Point - PreviousPoint;
		const float SegmentAlpha = Delta.IsNearlyZero() ? 0.0f : FMath::Clamp(
			FVector2D::DotProduct(DragCenter - PreviousPoint, Delta) / Delta.SizeSquared(), 0.0, 1.0);
		const float Distance = (PreviousPoint + Delta * SegmentAlpha - DragCenter).SizeSquared();
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			BestAlpha = FMath::Lerp(MinAlpha, MaxAlpha,
				(static_cast<float>(Segment - 1) + SegmentAlpha) / SegmentCount);
		}
		PreviousPoint = Point;
	}
	Edge->Modify(bMarkDirty);
	Edge->EdgeAlpha = BestAlpha;
	Edge->EdgeYOffset = 0.0f;
	const FVector2D Position = FMath::CubicInterp(Start, Tangent, End, Tangent, BestAlpha) - GetDesiredSize() * 0.5f;
	Edge->NodePosX = FMath::RoundToInt(Position.X);
	Edge->NodePosY = FMath::RoundToInt(Position.Y);
}

bool SComboSystemGraphNode::IsLive() const
{
	const auto* Graph = GraphNode ? Cast<UComboSystemGraph>(GraphNode->GetGraph()) : nullptr;
	if (!Graph) return false;
	if (Graph->ActiveSlot.IsNone())
	{
		return Graph->PreviewNode.Get() == GraphNode || Graph->PreviewEdge.Get() == GraphNode;
	}
	const auto* Recent = Graph->RecentEdge.Get();
	if (GraphNode->IsA<UComboSystemGraphEdge>()) return GraphNode == Recent;
	if (GraphNode->IsA<UComboSystemGraphJumpNode>()) return Recent && Recent->TargetNodeGuid == GraphNode->NodeGuid;
	if (GraphNode->IsA<UComboSystemGraphEntryNode>()) return Recent && Recent->SourceNodeGuid == GraphNode->NodeGuid;
	const auto* Slot = Cast<UComboSystemGraphNode>(GraphNode);
	return Slot && Slot->NodeData.NodeName == Graph->ActiveSlot;
}

FText SComboSystemGraphNode::GetLabel() const
{
	if (!GraphNode) return FText::GetEmpty();
	if (const auto* Edge = Cast<UComboSystemGraphEdge>(GraphNode))
	{
		return FText::FromString(Edge->GetTriggerLabel());
	}
	if (GraphNode->IsA<UComboSystemGraphEntryNode>()) return FText::FromString(TEXT("起点"));
	return GraphNode->GetNodeTitle(ENodeTitleType::EditableTitle);
}

FText SComboSystemGraphNode::GetAbilityText() const
{
	if (const auto* Edge = Cast<UComboSystemGraphEdge>(GraphNode))
	{
		return FText::FromString(FString::Printf(TEXT("优先级 %d    →  %s\n%s"), Edge->TransitionData.Priority,
			Edge->TransitionData.TargetSlotName.IsNone() ? TEXT("缺少目标") : *Edge->TransitionData.TargetSlotName.ToString(), *Edge->GetConditionLabel()));
	}
	const auto* Slot = Cast<UComboSystemGraphNode>(GraphNode);
	if (!Slot || !Slot->NodeData.AbilityClass) return FText::FromString(TEXT("未设置技能"));
	FString Name = Slot->NodeData.AbilityClass->GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	return FText::FromString(Name);
}

FText SComboSystemGraphNode::GetSummary() const
{
	if (const auto* Edge = Cast<UComboSystemGraphEdge>(GraphNode))
	{
		const auto& Data = Edge->TransitionData;
		FString Text = FString::Printf(TEXT("%s  →  %s\n优先级  %d"), *Edge->GetNodeTitle(ENodeTitleType::ListView).ToString(),
			*Data.TargetSlotName.ToString(), Data.Priority);
		Text += TEXT("\n") + Edge->GetConditionLabel();
		return FText::FromString(Text);
	}
	const auto* Slot = Cast<UComboSystemGraphNode>(GraphNode);
	if (!Slot || Slot->IsA<UComboSystemGraphJumpNode>() || Slot->IsA<UComboSystemGraphEntryNode>()) return GetLabel();
	return FText::FromString(FString::Printf(TEXT("%s\n打断窗口  %s    起点回退  %s"), *GetAbilityText().ToString(),
		Slot->NodeData.bEnableBlockWindow ? TEXT("开启") : TEXT("不限"), Slot->NodeData.bAllowRootFallback ? TEXT("允许") : TEXT("关闭")));
}

FSlateColor SComboSystemGraphNode::GetHeaderColor() const
{
	if (IsLive()) return FLinearColor(0.018f, 0.18f, 0.125f);
	if (const auto* Edge = Cast<UComboSystemGraphEdge>(GraphNode))
	{
		return Edge->TransitionData.Type == EComboTransitionType::Auto
			? FLinearColor(0.15f, 0.095f, 0.26f) : FLinearColor(0.14f, 0.085f, 0.038f);
	}
	if (Cast<UComboSystemGraphEntryNode>(GraphNode)) return FLinearColor(0.13f, 0.105f, 0.22f);
	if (Cast<UComboSystemGraphJumpNode>(GraphNode)) return FLinearColor(0.045f, 0.13f, 0.15f);
	return FLinearColor(0.034f, 0.055f, 0.085f);
}

FSlateColor SComboSystemGraphNode::GetCardBorderColor() const
{
	if (IsSelectedExclusively()) return FLinearColor(1.f, 0.65f, 0.12f);
	if (IsLive()) return FLinearColor(0.07f, 0.95f, 0.56f);
	if (const auto* Edge = Cast<UComboSystemGraphEdge>(GraphNode))
	{
		return Edge->TransitionData.Type == EComboTransitionType::Auto ? FLinearColor(0.49f, 0.33f, 0.75f) : FLinearColor(0.58f, 0.31f, 0.11f);
	}
	return FLinearColor(0.16f, 0.32f, 0.45f);
}

bool SComboSystemGraphNode::VerifyTitleText(const FText& InText, FText& OutErrorMessage)
{
	return OnVerifyNameTextChanged(InText, OutErrorMessage);
}

void SComboSystemGraphNode::CommitTitleText(const FText& InText, ETextCommit::Type CommitInfo)
{
	OnNameTextCommited(InText, CommitInfo);
}

bool SComboSystemGraphNode::IsTitleReadOnly() const
{
	return IsNameReadOnly();
}

bool SComboSystemGraphNode::IsTitleSelected() const
{
	return IsSelectedExclusively();
}

TSharedPtr<SGraphNode> FComboSystemGraphNodeFactory::CreateNode(UEdGraphNode* Node) const
{
	if (Cast<UComboSystemGraphNode>(Node) || Cast<UComboSystemGraphEdge>(Node))
	{
		return SNew(SComboSystemGraphNode, Node);
	}
	return nullptr;
}
