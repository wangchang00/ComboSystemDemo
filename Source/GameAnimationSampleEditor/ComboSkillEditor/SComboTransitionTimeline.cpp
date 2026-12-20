#include "SComboFlowPreview.h"
#include "../SkillEditor/SWcSkillViewport.h"
#include "ComboSystemGraphNode.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ComboFlowTransition"

namespace
{
	class STransitionTracks : public SLeafWidget
	{
	public:
		DECLARE_DELEGATE_TwoParams(FOnTiming, float, float);
		SLATE_BEGIN_ARGS(STransitionTracks) {}
			SLATE_ARGUMENT(TSharedPtr<SWcSkillViewport>, Viewport)
			SLATE_ATTRIBUTE(FText, SourceLabel)
			SLATE_ATTRIBUTE(FText, TargetLabel)
			SLATE_EVENT(FOnTiming, OnTiming)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			View = Args._Viewport;
			SourceLabel = Args._SourceLabel;
			TargetLabel = Args._TargetLabel;
			OnTiming = Args._OnTiming;
			ForceVolatile(true);
			SetClipping(EWidgetClipping::ClipToBounds);
			SetToolTipText(LOCTEXT("Drag", "上轨拖动橙线调整衔接点，下轨拖动绿线调整混合结束。点击其他位置预览对应姿势。"));
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 66); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&, FSlateWindowElementList& Out,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			const auto* Pair = View->GetTransition();
			if (!Pair) return Layer;
			const float W = G.GetLocalSize().X;
			const float Scale = PixelsPerSecond(G, *Pair);
			const float Cut = Left + Pair->Cut * Scale;
			const float End = Cut + Pair->Blend * Scale;
			auto Rect = [&](float X, float Y, float Width, float Height)
			{
				return G.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Y)));
			};
			auto Box = [&](int32 Z, float X, float Y, float Width, float Height, FLinearColor Color)
			{
				if (Width > 0.f) FSlateDrawElement::MakeBox(Out, Layer + Z, Rect(X, Y, Width, Height),
					FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Color);
			};
			auto Label = [&](float Y, FText Name)
			{
				Out.PushClip(FSlateClippingZone(Rect(3, Y, Left - 8, 22)));
				FSlateDrawElement::MakeText(Out, Layer + 2, Rect(4, Y + 3, Left - 8, 18), Name, FCoreStyle::GetDefaultFontStyle("Regular", 9));
				Out.PopClip();
			};
			const FLinearColor Orange(1.f, 0.44f, 0.08f);
			const FLinearColor Green(0.16f, 0.88f, 0.52f);
			Box(0, 0, 0, W, 66, FLinearColor(0.018f, 0.022f, 0.029f));
			Label(7, SourceLabel.Get());
			Label(33, TargetLabel.Get());
			Box(1, Left, 7, Pair->SourceLength * Scale, 22, FLinearColor(0.06f, 0.09f, 0.14f));
			Box(2, Left, 7, End - Left, 22, FLinearColor(0.05f, 0.25f, 0.52f));
			Box(2, Cut, 33, Pair->TargetLength * Scale, 22, FLinearColor(0.02f, 0.3f, 0.19f));
			Box(3, Cut, 7, End - Cut, 48, FLinearColor(1.f, 0.65f, 0.15f, 0.35f));
			Box(4, Cut - 1, 1, 2, 54, Orange);
			Box(4, Cut - 5, 1, 10, 6, Orange);
			Box(4, End - 1, 7, 2, 54, Green);
			Box(4, End - 5, 55, 10, 6, Green);
			if (Pair->bLoop) Box(4, Left + Pair->Begin() * Scale, 63, (Pair->End() - Pair->Begin()) * Scale, 2, FLinearColor(0.2f, 0.6f, 1.f));
			Box(5, Left + Pair->Time * Scale, 7, 1, 48, FLinearColor::White);
			return Layer + 5;
		}

		virtual FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
		{
			const auto* Pair = View->GetTransition();
			if (!Pair || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			const auto Point = G.AbsoluteToLocal(Event.GetScreenSpacePosition());
			const float Scale = PixelsPerSecond(G, *Pair);
			const float Cut = Left + Pair->Cut * Scale;
			const float End = Cut + Pair->Blend * Scale;
			if (Point.Y < 31 && FMath::Abs(Point.X - Cut) <= 10.f) Drag = EDrag::Cut;
			else if (Point.Y >= 31 && FMath::Abs(Point.X - End) <= 10.f) Drag = EDrag::Blend;
			else Drag = EDrag::Time;
			OriginalBlend = Pair->Blend;
			Grab = Drag == EDrag::Time ? 0.f : Point.X - (Drag == EDrag::Cut ? Cut : End);
			bResume = View->IsPlaying() && Drag != EDrag::Time;
			Update(G, Event);
			return FReply::Handled().CaptureMouse(SharedThis(this)).PreventThrottling();
		}
		virtual FReply OnMouseMove(const FGeometry& G, const FPointerEvent& Event) override
		{
			if (!HasMouseCapture()) return FReply::Unhandled();
			Update(G, Event);
			return FReply::Handled();
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override
		{
			if (!HasMouseCapture() || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
			if (const auto* Pair = View->GetTransition(); Pair && bResume) View->SeekTransition(Pair->Begin(), true);
			return FReply::Handled().ReleaseMouseCapture();
		}
	private:
		static constexpr float Left = 78.f;
		enum class EDrag { Time, Cut, Blend };
		EDrag Drag = EDrag::Time;
		float Grab = 0.f;
		float OriginalBlend = 0.f;
		bool bResume = false;
		TSharedPtr<SWcSkillViewport> View;
		TAttribute<FText> SourceLabel, TargetLabel;
		FOnTiming OnTiming;
		static float PixelsPerSecond(const FGeometry& G, const FWcTransitionPreview& Pair)
		{
			// 固定两段长度之和作为宽度，拖动衔接点不会改变时间比例。
			return FMath::Max(1.f, float(G.GetLocalSize().X) - Left - 7.f) / (Pair.SourceLength + Pair.TargetLength);
		}
		void Update(const FGeometry& G, const FPointerEvent& Event)
		{
			const auto* Pair = View->GetTransition();
			if (!Pair) return;
			const float Time = (G.AbsoluteToLocal(Event.GetScreenSpacePosition()).X - Left - Grab) / PixelsPerSecond(G, *Pair);
			if (Drag == EDrag::Cut) OnTiming.ExecuteIfBound(Time, OriginalBlend);
			else if (Drag == EDrag::Blend) OnTiming.ExecuteIfBound(Pair->Cut, Time - Pair->Cut);
			else View->SeekTransition(Time, false);
		}
	};
}

void SComboFlowPreview::EditTiming(float Cut, float Blend)
{
	if (!View->GetTransition() || !FMath::IsFinite(Cut) || !FMath::IsFinite(Blend)) return;
	View->SetTransitionTiming(Cut, Blend);
	const auto& Pair = *View->GetTransition();
	Timings.Add(PreviewEdgeId, FTiming{Pair.Cut, Pair.Blend});
}

TSharedRef<SWidget> SComboFlowPreview::MakeTransitionPanel()
{
	auto Field = [this](bool bCut)
	{
		return SNew(SNumericEntryBox<float>).MinValue(0.f).MaxFractionalDigits(3)
			.Label()[SNew(STextBlock).Text(bCut ? LOCTEXT("Cut", "衔接 s") : LOCTEXT("Blend", "混合 s"))
				.ColorAndOpacity(bCut ? FLinearColor(1.f, 0.55f, 0.13f) : FLinearColor(0.2f, 0.95f, 0.58f))]
			.ToolTipText(bCut ? LOCTEXT("CutTip", "从当前招式起播位置开始计时，橙线为下一招起点。")
				: LOCTEXT("BlendTip", "两招同时播放的时长，受剩余动画长度限制。设为 0 可直接切换。"))
			.Value_Lambda([this, bCut]() -> TOptional<float>
			{
				const auto* Pair = View->GetTransition();
				if (!Pair) return {};
				return bCut ? Pair->Cut : Pair->Blend;
			})
			.OnValueCommitted_Lambda([this, bCut](float Value, ETextCommit::Type Commit)
			{
				const auto* Pair = View->GetTransition();
				if (!Pair || Commit == ETextCommit::OnCleared) return;
				const bool bPlay = View->IsPlaying();
				EditTiming(bCut ? Value : Pair->Cut, bCut ? Pair->Blend : Value);
				if (bPlay) View->SeekTransition(Pair->Begin(), true);
			});
	};
	return SNew(SVerticalBox)
		.Visibility_Lambda([this] { return View->GetTransition() ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STransitionTracks).Viewport(View)
			.SourceLabel_Lambda([this] { return Current.IsValid() ? FText::FromName(Current->NodeData.NodeName) : FText::GetEmpty(); })
			.TargetLabel_Lambda([this]
			{
				return Branches.IsValidIndex(Choice) && Branches[Choice].Target.IsValid() ?
					FText::FromName(Branches[Choice].Target->NodeData.NodeName) : FText::GetEmpty();
			})
			.OnTiming(this, &SComboFlowPreview::EditTiming)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 3)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Field(true)]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(6, 0)[Field(false)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this] { return bLoopTransition ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					bLoopTransition = State == ECheckBoxState::Checked;
					if (auto* Pair = View->GetTransition())
					{
						Pair->bLoop = bLoopTransition;
						View->SeekTransition(Pair->Begin(), true);
					}
				})
				.ToolTipText(LOCTEXT("LoopTip", "循环蓝线范围，保留混合区前后各 0.4 秒。关闭后完整播放两招。"))
				[SNew(STextBlock).Text(LOCTEXT("Loop", "循环衔接"))]
			]
		];
}

#undef LOCTEXT_NAMESPACE
