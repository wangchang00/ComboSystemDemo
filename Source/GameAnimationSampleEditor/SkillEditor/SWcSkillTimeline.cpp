#include "SWcSkillTimeline.h"

#include "SWcSkillViewport.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "InputCoreTypes.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

void SWcSkillTimeline::Construct(const FArguments& Args)
{
	Viewport = Args._Viewport;
	SetClipping(EWidgetClipping::ClipToBounds);
	ForceVolatile(true);
}

void SWcSkillTimeline::RefreshTracks(UAnimMontage* Montage)
{
	if (Source.Get() != Montage || Source.IsStale())
	{
		Pan.Reset();
		Drag = EDrag::None;
		Select(FGuid());
		Source = Montage;
		Offset = 0.f;
		Zoom = 1.f;
		FirstRow = 0;
		RevealRow = INDEX_NONE;
		ActiveTrack = 0;
		LockedTracks.Reset();
		HiddenTracks.Reset();
	}

	Rows.Reset();
	Items.Reset();
	LaneRows.Reset();
	Length = Montage ? Montage->GetPlayLength() : 0.f;
	if (Length <= 0.f)
	{
		Pan.Reset();
		Select(FGuid());
		return;
	}

	Rows.Add(TEXT("Section"));
	for (int32 Index = 0; Index < Montage->GetNumSections(); ++Index)
	{
		float Start, End;
		Montage->GetSectionStartAndEndTime(Index, Start, End);
		Items.Add({EKind::Section, 0, Start, End, Montage->CompositeSections[Index].SectionName.ToString()});
	}
	for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
	{
		const int32 Row = Rows.Add(Slot.SlotName.ToString());
		for (const FAnimSegment& Segment : Slot.AnimTrack.AnimSegments)
		{
			Items.Add({EKind::Segment, Row, Segment.StartPos, Segment.GetEndPos(), GetNameSafe(Segment.GetAnimReference().Get())});
		}
	}

	NotifyBase = Rows.Num();
	ActiveTrack = FMath::Clamp(ActiveTrack, 0, FMath::Max(0, Montage->AnimNotifyTracks.Num() - 1));
	for (const FAnimNotifyTrack& Track : Montage->AnimNotifyTracks)
	{
		Rows.Add(Track.TrackName.ToString());
	}
	if (Rows.Num() == NotifyBase) Rows.Add(TEXT("Notify"));
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (TrackHidden(Event.TrackIndex)) continue;
		const int32 Row = Montage->AnimNotifyTracks.IsValidIndex(Event.TrackIndex) ? NotifyBase + Event.TrackIndex : NotifyBase;
		const float Start = Event.GetTime();
		const bool bState = Event.NotifyStateClass != nullptr || Event.GetDuration() > 0.f;
		FString Name = NotifyDisplayName(Event).ToString();
		FItem& Item = Items.Add_GetRef({bState ? EKind::State : EKind::Notify, Row, Start, Start + Event.GetDuration(), MoveTemp(Name), Event.Guid});
		if (Event.NotifyStateClass) Item.Tint = Event.NotifyStateClass->GetEditorColor();
		else if (Event.Notify) Item.Tint = Event.Notify->GetEditorColor();
		else Item.Tint = FLinearColor(1.f, 0.55f, 0.12f);
		Item.Tint.A = 1.f;
		if (Original.Guid == Event.Guid && Drag != EDrag::None && Drag != EDrag::Scrub)
		{
			if (Item.Start != Original.Start || Item.End != Original.End || Item.Row != Original.Row)
				Drag = EDrag::None;
		}
	}
	if (const auto* Event = FindSelected(); Event && TrackEditable(Event->TrackIndex))
	{
		ActiveTrack = Event->TrackIndex;
	}
	else if (Selected.IsValid())
	{
		Drag = EDrag::None;
		Select(FGuid());
	}
	UpdateDetails();
}

int32 SWcSkillTimeline::LaneAt(float Y) const
{
	return Y < RowHeight ? INDEX_NONE : FirstRow + FMath::FloorToInt(Y / RowHeight) - 1;
}

int32 SWcSkillTimeline::RowAt(float Y) const
{
	const int32 Lane = LaneAt(Y);
	return LaneRows.IsValidIndex(Lane) ? LaneRows[Lane] : INDEX_NONE;
}

const SWcSkillTimeline::FItem* SWcSkillTimeline::HitNotify(int32 Lane, float X) const
{
	if (Lane < 0 || X < LabelWidth) return nullptr;
	return Items.FindByPredicate([=](const FItem& Item)
	{
		return Item.Lane == Lane && Item.Guid.IsValid() && X >= Item.Left && X <= Item.Right;
	});
}

void SWcSkillTimeline::LayoutItems(float Width)
{
	LaneRows.Reset();
	Counts.Init(0, Rows.Num());
	if (Length <= 0.f || Width <= LabelWidth) return;
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	const auto Font = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	const float Scale = (Width - LabelWidth) * Zoom / Length;
	auto Place = [&](FItem& Item)
	{
		const float Start = LabelWidth + (Item.Start - Offset) * Scale;
		const float End = LabelWidth + (Item.End - Offset) * Scale;
		const bool bPoint = Item.Kind == EKind::Notify;
		const float NameWidth = FMath::Min(172.f, float(Measure->Measure(Item.Name, Font).X) + 6.f);
		Item.Left = Start - (bPoint ? 8.f : 3.f);
		Item.Right = End + (bPoint ? 8.f : 3.f);
		Item.LabelX = FMath::Max(LabelWidth, Start) + (bPoint ? 11.f : 7.f);
		Item.LabelEnd = FMath::Min(Width, End) - 6.f;
		if (Item.LabelEnd - Item.LabelX < NameWidth)
		{
			// 短状态的文字放在时间区间外，不拉长真实判定范围。
			const float After = End + (bPoint ? 11.f : 7.f);
			const float Before = Start - (bPoint ? 11.f : 7.f);
			if (After + NameWidth > Width && Before - LabelWidth > FMath::Max(Width - After, Item.LabelEnd - Item.LabelX))
			{
				Item.LabelEnd = Before;
				Item.LabelX = FMath::Max(LabelWidth + 3.f, Before - NameWidth);
				Item.Left = Item.LabelX - 3.f;
			}
			else if (Width - After > Item.LabelEnd - Item.LabelX)
			{
				Item.LabelX = After;
				Item.LabelEnd = FMath::Min(Width, After + NameWidth);
				Item.Right = Item.LabelEnd + 2.f;
			}
		}
	};

	Items.Sort([](const FItem& A, const FItem& B)
	{
		return A.Row != B.Row ? A.Row < B.Row : A.Start < B.Start;
	});
	int32 Index = 0;
	TArray<float, TInlineAllocator<8>> Ends;
	for (int32 Row = 0; Row < Rows.Num(); ++Row)
	{
		Ends.Reset();
		const int32 Base = LaneRows.Add(Row);
		while (Index < Items.Num() && Items[Index].Row == Row)
		{
			FItem& Item = Items[Index++];
			if (Row < NotifyBase) { Item.Lane = Base; continue; }
			Item.Lane = INDEX_NONE;
			++Counts[Row];
			if (Item.End < Offset || Item.Start > Offset + Length / Zoom) continue;
			Place(Item);
			int32 Slot = 0;
			while (Slot < Ends.Num() && Ends[Slot] + 4.f > Item.Left) ++Slot;
			if (Slot == Ends.Num())
			{
				if (Slot > 0) LaneRows.Add(Row);
				Ends.Add(Item.Right);
			}
			else Ends[Slot] = Item.Right;
			Item.Lane = Base + Slot;
		}
	}

	// 拖动时保持源轨道高度稳定，避免鼠标下的目标轨道跳动。
	if (Drag != EDrag::None && Drag != EDrag::Scrub && Rows.IsValidIndex(Pending.Row))
	{
		if (FItem* SourceItem = Items.FindByPredicate([this](const FItem& It) { return It.Guid == Original.Guid; }))
		{
			FItem Preview = Pending;
			Place(Preview);
			Preview.Lane = Pending.Row == Original.Row ? SourceItem->Lane : LaneRows.Find(Pending.Row);
			if (bCopyDrag) Items.Add(Preview);
			else *SourceItem = Preview;
		}
	}
	if (RevealRow != INDEX_NONE)
	{
		FirstRow = LaneRows.Find(RevealRow);
		for (const auto& Item : Items)
			if (Item.Row == RevealRow && Item.Guid == Selected && Item.Lane >= 0) FirstRow = Item.Lane;
		RevealRow = INDEX_NONE;
	}
}

void SWcSkillTimeline::OnMouseLeave(const FPointerEvent& Event)
{
	Hovered.Invalidate();
	SLeafWidget::OnMouseLeave(Event);
}

void SWcSkillTimeline::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
	// 原生编辑器的拖动和撤销可以直接改变数组，快照不保留任何数组元素指针。
	const auto View = Viewport.Pin();
	RefreshTracks(View ? View->GetMontage() : nullptr);
	Offset = FMath::Clamp(Offset, 0.f, Length - Length / Zoom);
	LayoutItems(Geometry.GetLocalSize().X);
	const int32 VisibleRows = FMath::Max(1, FMath::FloorToInt(Geometry.GetLocalSize().Y / RowHeight) - 1);
	FirstRow = FMath::Clamp(FirstRow, 0, FMath::Max(0, LaneRows.Num() - VisibleRows));
}

float SWcSkillTimeline::TimeAt(float X, float Width) const
{
	const float Alpha = FMath::Clamp((X - LabelWidth) / FMath::Max(1.f, Width - LabelWidth), 0.f, 1.f);
	return Offset + Alpha * Length / Zoom;
}

void SWcSkillTimeline::Scrub(float X, float Width)
{
	if (const auto View = Viewport.Pin())
	{
		View->ScrubTo(Snap(TimeAt(X, Width)));
	}
}

FReply SWcSkillTimeline::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	if (Length <= 0.f || HasMouseCapture())
		return FReply::Unhandled();
	const float Width = Geometry.GetLocalSize().X;
	const int32 Row = RowAt(Point.Y);
	const float Time = TimeAt(Point.X, Width);
	const float Tolerance = Length / Zoom * 7.f / FMath::Max(Width - LabelWidth, 1.f);
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton && Event.GetEffectingButton() != EKeys::RightMouseButton)
		return FReply::Unhandled();
	// 先记住用户看到的通知。时间框失焦会提交旧选区并重建 Items，不能保留元素指针。
	const FItem* Clicked = HitNotify(LaneAt(Point.Y), Point.X);
	const FGuid HitGuid = Clicked ? Clicked->Guid : FGuid();
	for (const auto& WeakInput : TimingInputs)
	{
		if (const auto Input = WeakInput.Pin(); Input && Input->HasUserFocusedDescendants(Event.GetUserIndex()))
		{
			FSlateApplication::Get().SetUserFocus(Event.GetUserIndex(), SharedThis(this), EFocusCause::Mouse);
			break;
		}
	}
	const bool bNotifyRow = Point.Y >= RowHeight && Row >= NotifyBase && Rows.IsValidIndex(Row) && CanEdit();
	// 缩放后，右键松开时再区分菜单和平移，拖过通知不改变选区。
	if (Event.GetEffectingButton() == EKeys::RightMouseButton && Point.X >= LabelWidth && Zoom > 1.f)
	{
		Pan = FPan{Offset, Time, bNotifyRow ? Row - NotifyBase : INDEX_NONE, HitGuid};
		GrabScreenPosition = Event.GetScreenSpacePosition();
		bDragStarted = false;
		return FReply::Handled().SetUserFocus(SharedThis(this)).CaptureMouse(SharedThis(this));
	}
	if (bNotifyRow)
	{
		ActiveTrack = Row - NotifyBase;
		const FItem* Hit = HitGuid.IsValid() ? Items.FindByPredicate([HitGuid](const FItem& Item) { return Item.Guid == HitGuid; }) : nullptr;
		if (Hit && !TrackEditable(Hit->Row - NotifyBase)) Hit = nullptr;
		if (Event.GetEffectingButton() == EKeys::RightMouseButton)
		{
			Select(Hit ? Hit->Guid : FGuid());
			ShowMenu(Event, Point.X >= LabelWidth ? Time : Viewport.Pin()->GetPosition(), Row - NotifyBase);
			return FReply::Handled();
		}
		if (Point.X < LabelWidth && Event.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			Select(FGuid());
			return FReply::Handled().SetUserFocus(SharedThis(this));
		}
		if (Hit && Event.GetEffectingButton() == EKeys::LeftMouseButton)
		{
			Original = Pending = *Hit;
			GrabScreenPosition = Event.GetScreenSpacePosition();
			bDragStarted = false;
			GrabTime = Time;
			Select(Original.Guid);
			Drag = EDrag::Move;
			bCopyDrag = Event.IsAltDown();
			if (!bCopyDrag && Original.Kind == EKind::State)
			{
				const float Edge = FMath::Min(Tolerance, (Original.End - Original.Start) * 0.3f);
				if (FMath::Abs(Time - Original.Start) <= Edge) Drag = EDrag::Start;
				else if (FMath::Abs(Time - Original.End) <= Edge) Drag = EDrag::End;
			}
			Viewport.Pin()->ScrubTo(Drag == EDrag::End ? Original.End : Original.Start);
			return FReply::Handled().SetUserFocus(SharedThis(this)).CaptureMouse(SharedThis(this));
		}
	}
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton || Point.X < LabelWidth) return FReply::Unhandled();
	Select(FGuid());
	Drag = EDrag::Scrub;
	Scrub(Point.X, Geometry.GetLocalSize().X);
	return FReply::Handled().SetUserFocus(SharedThis(this)).CaptureMouse(SharedThis(this));
}

FReply SWcSkillTimeline::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Pan.IsSet())
	{
		if (Event.GetEffectingButton() != EKeys::RightMouseButton) return FReply::Handled();
		UpdatePointerDrag(Geometry, Event);
		const FPan Click = Pan.GetValue();
		Pan.Reset();
		if (!bDragStarted && Click.Track != INDEX_NONE && CanEdit() && Rows.IsValidIndex(NotifyBase + Click.Track))
		{
			ActiveTrack = Click.Track;
			Select(TrackEditable(Click.Track) ? Click.Hit : FGuid());
			ShowMenu(Event, Click.Time, Click.Track);
		}
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (HasMouseCapture() && Event.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (Drag == EDrag::Scrub)
			Scrub(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X, Geometry.GetLocalSize().X);
		else if (Drag != EDrag::None)
		{
			UpdatePointerDrag(Geometry, Event);
			CommitDrag();
		}
		Drag = EDrag::None;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return FReply::Unhandled();
}

void SWcSkillTimeline::UpdatePointerDrag(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragStarted)
	{
		const FVector2D Delta = FVector2D(Event.GetScreenSpacePosition()) - GrabScreenPosition;
		if (Delta.SizeSquared() < FSlateApplication::Get().GetDragTriggerDistanceSquared()) return;
		bDragStarted = true;
	}
	const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	if (Pan.IsSet())
	{
		const float DeltaX = Point.X - Geometry.AbsoluteToLocal(GrabScreenPosition).X;
		const float Visible = Length / Zoom;
		const float Width = FMath::Max(1.f, Geometry.GetLocalSize().X - LabelWidth);
		Offset = FMath::Clamp(Pan->InitialOffset - DeltaX * Visible / Width, 0.f, Length - Visible);
		return;
	}
	UpdateDrag(TimeAt(Point.X, Geometry.GetLocalSize().X), RowAt(Point.Y));
}

FReply SWcSkillTimeline::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	const FVector2D Point = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
	const float Width = Geometry.GetLocalSize().X;
	if (HasMouseCapture())
	{
		if (Drag == EDrag::Scrub) Scrub(Point.X, Width);
		else if (Pan.IsSet() || Drag != EDrag::None) UpdatePointerDrag(Geometry, Event);
		return FReply::Handled();
	}

	const int32 Row = RowAt(Point.Y);
	Hovered.Invalidate();
	FString Tip = TEXT("右键单击通知轨道添加  ·  左键拖动定位  ·  Ctrl + 滚轮缩放  ·  右键拖动或 Shift + 滚轮平移  ·  双击复位");
	if (Point.X < LabelWidth && Rows.IsValidIndex(Row) && Point.Y >= RowHeight)
	{
		Tip = Rows[Row];
		if (Row >= NotifyBase) Tip += TEXT("   ·   右键管理轨道");
	}
	else if (Point.X >= LabelWidth && Point.Y >= RowHeight)
	{
		if (const FItem* Item = HitNotify(LaneAt(Point.Y), Point.X))
		{
			Hovered = Item->Guid;
			const double FPS = FramesPerSecond();
			Tip = Item->Name + FString::Printf(TEXT("\n开始  %.3f s  ·  第 %d 帧"), Item->Start, FMath::RoundToInt32(Item->Start * FPS));
			if (Item->Kind == EKind::State)
				Tip += FString::Printf(TEXT("\n结束  %.3f s  ·  持续 %.3f s  (%d 帧)"), Item->End, Item->End - Item->Start,
					FMath::RoundToInt32((Item->End - Item->Start) * FPS));
			if (!TrackEditable(Row - NotifyBase)) Tip += TEXT("\n轨道只读");
		}
		else if (Row >= 0 && Row < NotifyBase)
		{
			const float Time = TimeAt(Point.X, Width);
			for (const auto& Clip : Items)
				if (Clip.Row == Row && Time >= Clip.Start && Time <= Clip.End)
					Tip = Clip.Name + FString::Printf(TEXT("   %.3f – %.3f s"), Clip.Start, Clip.End);
		}
	}
	SetToolTipText(FText::FromString(Tip));
	return FReply::Unhandled();
}

FReply SWcSkillTimeline::OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (HasMouseCapture()) return FReply::Handled();
	const float Delta = Event.GetWheelDelta();
	if (Event.IsControlDown())
	{
		const float X = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()).X;
		const float Width = Geometry.GetLocalSize().X;
		const float Anchor = TimeAt(X, Width);
		Zoom = FMath::Clamp(Zoom * FMath::Pow(1.25f, Delta), 1.f, 64.f);
		Offset += Anchor - TimeAt(X, Width);
	}
	else if (Event.IsShiftDown())
	{
		Offset -= Delta * 0.1f * Length / Zoom;
	}
	else
	{
		FirstRow = FMath::Clamp(FirstRow - FMath::RoundToInt(Delta), 0, LaneRows.Num());
	}
	Offset = FMath::Clamp(Offset, 0.f, Length - Length / Zoom);
	return FReply::Handled();
}

FReply SWcSkillTimeline::OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::RightMouseButton) return OnMouseButtonDown(Geometry, Event);
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
	Zoom = 1.f;
	Offset = 0.f;
	FirstRow = 0;
	return FReply::Handled();
}

int32 SWcSkillTimeline::OnPaint(const FPaintArgs&, const FGeometry& G, const FSlateRect&,
	FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const float W = G.GetLocalSize().X;
	const float H = G.GetLocalSize().Y;
	const auto* Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const auto Font = FCoreStyle::GetDefaultFontStyle("Regular", 9);
	auto Rect = [&](float X, float Y, float Width, float Height)
	{
		return G.ToPaintGeometry(FVector2f(Width, Height), FSlateLayoutTransform(FVector2f(X, Y)));
	};
	auto Box = [&](int32 Z, float X, float Y, float Width, float Height, FLinearColor Color)
	{
		if (Width > 0 && Height > 0)
			FSlateDrawElement::MakeBox(Out, Layer + Z, Rect(X, Y, Width, Height), Brush, ESlateDrawEffect::None, Color);
	};
	const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	auto Text = [&](float X, float Y, float Width, const FString& String, FLinearColor Color = FLinearColor::White)
	{
		if (Width < 6) return;
		auto Area = Rect(X, Y, Width, RowHeight);
		Out.PushClip(FSlateClippingZone(Area));
		FString Label = String;
		const auto Size = Measure->Measure(String, Font);
		if (Size.X > Width)
		{
			const int32 Cut = Measure->FindLastWholeCharacterIndexBeforeOffset(String, Font, FMath::Max(0, int32(Width) - 14));
			Label = String.Left(FMath::Max(0, Cut + 1)) + TEXT("…");
		}
		FSlateDrawElement::MakeText(Out, Layer + 7, Rect(X, Y + (RowHeight - Size.Y) * 0.5f, Width, Size.Y),
			Label, Font, ESlateDrawEffect::None, Color);
		Out.PopClip();
	};

	Box(0, 0, 0, W, H, FLinearColor(0.018f, 0.022f, 0.03f));
	if (Length <= 0 || W <= LabelWidth)
	{
		Text(12, 0, W - 12, TEXT("暂无蒙太奇时间轴"));
		return Layer + 7;
	}

	const float Scale = (W - LabelWidth) * Zoom / Length;
	auto XAt = [&](float Time) { return LabelWidth + (Time - Offset) * Scale; };
	const auto View = Viewport.Pin();
	const float Position = View ? View->GetPosition() : 0.f;
	Text(10, 0, LabelWidth - 12, FString::Printf(TEXT("%.3f s    ×%.1f"), Position, Zoom));
	for (int32 Lane = FirstRow; Lane < LaneRows.Num(); ++Lane)
	{
		const float Y = RowHeight * (Lane - FirstRow + 1);
		if (Y >= H) break;
		const int32 Row = LaneRows[Lane];
		const int32 Track = Row - NotifyBase;
		const bool bActive = Track >= 0 && Track == ActiveTrack;
		const bool bFirst = Lane == FirstRow || LaneRows[Lane - 1] != Row;
		const bool bLast = Lane + 1 == LaneRows.Num() || LaneRows[Lane + 1] != Row;
		const float Height = RowHeight - (bLast ? 1.f : 0.f);
		Box(1, 0, Y, W, Height, bActive ? FLinearColor(0.035f, 0.075f, 0.115f) :
			Row % 2 ? FLinearColor(0.04f, 0.048f, 0.06f) : FLinearColor(0.03f, 0.035f, 0.045f));
		if (Track < 0)
		{
			Text(10, Y, LabelWidth - 14, Rows[Row]);
			continue;
		}
		const bool bHidden = TrackHidden(Track);
		const bool bLocked = !bHidden && !TrackEditable(Track);
		Box(2, 0, Y, LabelWidth - 1, Height, bActive ? FLinearColor(0.05f, 0.15f, 0.26f) : FLinearColor(0.055f, 0.065f, 0.08f));
		if (Source.IsValid() && Source->AnimNotifyTracks.IsValidIndex(Track))
			Box(3, 0, Y, 4, Height, Source->AnimNotifyTracks[Track].TrackColor);
		if (bFirst)
		{
			const FLinearColor Muted(0.48f, 0.58f, 0.7f);
			Box(3, 10, Y + 6, 28, 18, FLinearColor(0.018f, 0.03f, 0.05f));
			Text(14, Y, 23, FString::Printf(TEXT("%02d"), Track + 1), Muted);
			const FString Title = Rows[Row].IsNumeric() ? TEXT("Notify  ") + Rows[Row] : Rows[Row];
			Text(44, Y, LabelWidth - 86, Title, bHidden ? Muted : FLinearColor::White);
			const FString Status = bHidden ? TEXT("隐藏") : bLocked ? TEXT("锁定") : FString::FromInt(Counts[Row]);
			Text(LabelWidth - 36, Y, 34, Status, bLocked ? FLinearColor(1.f, 0.67f, 0.25f) : Muted);
		}
	}
	Box(3, LabelWidth - 1, 0, 1, H, FLinearColor(0.12f, 0.16f, 0.2f));

	Out.PushClip(FSlateClippingZone(Rect(LabelWidth, 0, W - LabelWidth, H)));
	const double FPS = FramesPerSecond();
	if (Scale / FPS >= 6.0)
	{
		const int32 LastFrame = FMath::FloorToInt((Offset + Length / Zoom) * FPS);
		for (int32 Frame = FMath::CeilToInt(Offset * FPS); Frame <= LastFrame; ++Frame)
		{
			Box(2, XAt(Frame / FPS), RowHeight - 5, 1, H, FLinearColor(1, 1, 1, 0.045f));
		}
	}
	const float RawStep = 75.f / Scale;
	const float Unit = FMath::Pow(10.f, FMath::FloorToFloat(FMath::LogX(10.f, RawStep)));
	const float Step = Unit * (RawStep <= Unit ? 1.f : RawStep <= 2 * Unit ? 2.f : RawStep <= 5 * Unit ? 5.f : 10.f);
	const int32 FirstTick = FMath::CeilToInt(Offset / Step);
	for (int32 TickIndex = FirstTick; TickIndex * Step <= Offset + Length / Zoom; ++TickIndex)
	{
		const float Time = TickIndex * Step;
		const float X = XAt(Time);
		Box(2, X, 0, 1, H, FLinearColor(1, 1, 1, 0.12f));
		Text(X + 4, 0, Step * Scale - 6, FString::Printf(TEXT("%.3f"), Time));
	}

	for (const FItem& Item : Items)
	{
		const float Y = RowHeight * (Item.Lane - FirstRow + 1);
		if (Item.Lane < FirstRow || Y >= H || Item.End < Offset || Item.Start > Offset + Length / Zoom) continue;
		const float X = XAt(Item.Start);
		const float Right = XAt(Item.End);
		const bool bPlaying = Position >= Item.Start && Position < Item.End;
		if (Item.Row < NotifyBase)
		{
			const FLinearColor Color = Item.Kind == EKind::Section ?
				FLinearColor(0.14f, 0.09f, 0.26f) : FLinearColor(0.04f, 0.15f, 0.29f);
			Box(3, X, Y + 4, Right - X - 1, RowHeight - 8, bPlaying ? Color * 1.4f : Color);
			const float Left = FMath::Max(X, LabelWidth) + 6;
			Text(Left, Y, Right - Left - 4, Item.Name);
			continue;
		}

		const bool bSelected = Selected.IsValid() && Selected == Item.Guid;
		const bool bHover = Hovered.IsValid() && Hovered == Item.Guid;
		const bool bPoint = Item.Kind == EKind::Notify;
		const bool bLocked = !TrackEditable(Item.Row - NotifyBase);
		const FLinearColor Accent = bLocked ? FLinearColor(0.34f, 0.36f, 0.4f) :
			FMath::Lerp(Item.Tint, FLinearColor::White, 0.18f);
		const FLinearColor Edge = bSelected ? FLinearColor(1.f, 0.68f, 0.14f) : bHover ? FLinearColor::White : Accent;
		const FLinearColor Base(0.014f, 0.019f, 0.028f);
		const float Top = Y + 4;
		const float Height = RowHeight - 8;
		const float Span = Item.Right - Item.Left;
		if (bSelected || bHover)
			Box(3, Item.Left - 1, Top - 1, Span + 2, Height + 2, Edge);
		Box(4, Item.Left, Top, Span, Height, FMath::Lerp(Base, Accent, bPoint ? 0.13f : 0.045f));
		if (bPoint)
		{
			FSlateDrawElement::MakeRotatedBox(Out, Layer + 5, Rect(X - 4.5f, Y + RowHeight / 2 - 4.5f, 9, 9),
				Brush, ESlateDrawEffect::None, UE_PI / 4.f, TOptional<FVector2f>(), FSlateDrawElement::RelativeToElement, Edge);
		}
		else
		{
			const float DurationWidth = FMath::Max(1.f, Right - X);
			Box(5, X, Top, DurationWidth, Height, FMath::Lerp(Base, Accent, bPlaying ? 0.25f : 0.135f));
			Box(5, X, Top, DurationWidth, 2, Accent);
			const float Handle = FMath::Min(DurationWidth * 0.3f, bHover || bSelected ? 4.f : 2.f);
			Box(6, X, Top, Handle, Height, Edge);
			Box(6, Right - Handle, Top, Handle, Height, Edge);
		}
		Text(Item.LabelX, Y, Item.LabelEnd - Item.LabelX, Item.Name,
			bLocked ? FLinearColor(0.55f, 0.58f, 0.62f) : FLinearColor::White);
	}

	const FLinearColor CursorColor(1.f, 0.22f, 0.09f);
	const float CursorX = FMath::Clamp(XAt(Position), LabelWidth, W - 2);
	if (Position >= Offset && Position <= Offset + Length / Zoom)
	{
		Box(8, CursorX, 0, 2, H, CursorColor);
		Box(8, CursorX - 4, 0, 10, 6, CursorColor);
	}
	Out.PopClip();
	return Layer + 8;
}
