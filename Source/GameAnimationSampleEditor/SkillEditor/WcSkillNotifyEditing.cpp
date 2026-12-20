#include "SWcSkillTimeline.h"

#include "SWcSkillViewport.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ClassViewerFilter.h"
#include "ClassViewerModule.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "IDetailsView.h"
#include "InputCoreTypes.h"
#include "Misc/MessageDialog.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "UObject/StrongObjectPtr.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillNotifyEditing"

namespace
{
	constexpr float MinStateSeconds = 0.001f;
	// 技能窗口共享的临时快照，复制后即使原通知被修改或删除也能粘贴。
	TStrongObjectPtr<UAnimMontage> NotifyClipboard;

	FAnimNotifyEvent CopyEvent(const FAnimNotifyEvent& From, UAnimMontage* Outer)
	{
		FAnimNotifyEvent Copy = From;
		Copy.Guid = FGuid::NewGuid();
		if (From.Notify)
		{
			Copy.Notify = DuplicateObject(From.Notify.Get(), Outer, MakeUniqueObjectName(Outer, From.Notify->GetClass()));
			Copy.Notify->SetFlags(RF_Transactional);
		}
		if (From.NotifyStateClass)
		{
			Copy.NotifyStateClass = DuplicateObject(From.NotifyStateClass.Get(), Outer, MakeUniqueObjectName(Outer, From.NotifyStateClass->GetClass()));
			Copy.NotifyStateClass->SetFlags(RF_Transactional);
		}
		return Copy;
	}
	constexpr EClassFlags Excluded = CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists | CLASS_Hidden;

	class FWcNotifyFilter : public IClassViewerFilter
	{
	public:
		explicit FWcNotifyFilter(UClass* InBase) : Base(InBase) {}
		virtual bool IsClassAllowed(const FClassViewerInitializationOptions&, const UClass* Type,
			TSharedRef<FClassViewerFilterFuncs>) override
		{
			return Type->IsChildOf(Base) && !Type->HasAnyClassFlags(Excluded);
		}
		virtual bool IsUnloadedClassAllowed(const FClassViewerInitializationOptions&,
			const TSharedRef<const IUnloadedBlueprintData> Type, TSharedRef<FClassViewerFilterFuncs>) override
		{
			return Type->IsChildOf(Base) && !Type->HasAnyClassFlags(Excluded);
		}
	private:
		UClass* Base;
	};

	void Relink(UAnimMontage* Montage, FAnimNotifyEvent& Event, float Start, float Duration)
	{
		const int32 StartSlot = Montage->SlotAnimTracks.IsValidIndex(Event.GetSlotIndex()) ? Event.GetSlotIndex() : 0;
		const int32 EndSlot = Montage->SlotAnimTracks.IsValidIndex(Event.EndLink.GetSlotIndex()) ? Event.EndLink.GetSlotIndex() : StartSlot;
		Event.Link(Montage, Start, StartSlot);
		Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Montage->CalculateOffsetForNotify(Start));
		if (Event.NotifyStateClass)
		{
			Event.SetDuration(Duration);
			Event.EndLink.Link(Montage, Start + Duration, EndSlot);
			Event.EndTriggerTimeOffset = GetTriggerTimeOffsetForType(Montage->CalculateOffsetForNotify(Start + Duration));
		}
	}
}

bool SWcSkillTimeline::CanEdit() const
{
	const auto View = Viewport.Pin();
	return View && Source.IsValid() && View->GetMontage() == Source.Get() && !Source->HasParentAsset()
		&& !Source->SlotAnimTracks.IsEmpty() && Source->GetPlayLength() >= MinStateSeconds;
}

FAnimNotifyEvent* SWcSkillTimeline::FindSelected() const
{
	if (!Source.IsValid() || !Selected.IsValid()) return nullptr;
	return Source->Notifies.FindByPredicate([this](const FAnimNotifyEvent& Event) { return Event.Guid == Selected; });
}

void SWcSkillTimeline::Select(FGuid Guid)
{
	Selected = Guid;
	if (const auto* Event = FindSelected())
	{
		ActiveTrack = Event->TrackIndex;
		bShowFavorites = false;
	}
	UpdateDetails();
}

void SWcSkillTimeline::PublishChanges()
{
	UAnimMontage* Montage = Source.Get();
	Montage->RefreshCacheData();
	Montage->PostEditChange();
	Montage->MarkPackageDirty();
	RefreshTracks(Montage);
}

void SWcSkillTimeline::ClearClipboard()
{
	NotifyClipboard.Reset();
}

void SWcSkillTimeline::CopySelected()
{
	const auto* Event = FindSelected();
	if (!Event) return;
	NotifyClipboard.Reset(NewObject<UAnimMontage>(GetTransientPackage(), NAME_None, RF_Transient));
	NotifyClipboard->Notifies.Add(CopyEvent(*Event, NotifyClipboard.Get()));
}

void SWcSkillTimeline::Paste(float Time, int32 Track)
{
	if (NotifyClipboard.IsValid() && !NotifyClipboard->Notifies.IsEmpty())
		CloneNotify(NotifyClipboard->Notifies[0], Snap(Time), Track);
}

void SWcSkillTimeline::DuplicateSelected()
{
	const auto* Event = FindSelected();
	if (!Event) return;
	const float Step = 1.f / FramesPerSecond();
	const float Span = Event->GetDuration();
	float Start = Event->GetTime() + FMath::Max(Step, Span);
	if (Start + Span > Length) Start = FMath::Max(0.f, Event->GetTime() - FMath::Max(Step, Span));
	CloneNotify(*Event, Snap(Start), Event->TrackIndex);
}

void SWcSkillTimeline::CloneNotify(const FAnimNotifyEvent& From, float Time, int32 Track)
{
	if (!TrackEditable(Track) || !Source->AnimNotifyTracks.IsValidIndex(Track)) return;
	UAnimMontage* Montage = Source.Get();
	if ((From.Notify && !From.Notify->CanBePlaced(Montage)) ||
		(From.NotifyStateClass && !From.NotifyStateClass->CanBePlaced(Montage)) ||
		(!From.Notify && !From.NotifyStateClass && From.GetLinkedMontage() && From.GetLinkedMontage()->GetSkeleton() != Montage->GetSkeleton()))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("CannotPaste", "该通知与目标蒙太奇或骨架不兼容。"));
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("PasteNotify", "复制蒙太奇通知"));
	Montage->Modify();
	FAnimNotifyEvent Copy = CopyEvent(From, Montage);
	const float Span = From.NotifyStateClass ? FMath::Clamp(From.GetDuration(), MinStateSeconds, Length) : 0.f;
	Relink(Montage, Copy, FMath::Clamp(Time, 0.f, Length - Span), Span);
	Copy.TrackIndex = ResolveTrack(Track, Copy.GetTime());
	Selected = Copy.Guid;
	Montage->Notifies.Add(MoveTemp(Copy));
	PublishChanges();
	if (const auto* Event = FindSelected()) JumpTo(Event->GetTime());
}

void SWcSkillTimeline::AddNotify(UClass* Type, float Time, int32 Track)
{
	if (!TrackEditable(Track) || !IsValid(Type) || Type->HasAnyClassFlags(Excluded) || !FMath::IsFinite(Time)) return;
	UAnimMontage* Montage = Source.Get();
	if (!Montage->AnimNotifyTracks.IsValidIndex(Track) && !(Track == 0 && Montage->AnimNotifyTracks.IsEmpty())) return;
	const UAnimNotify* Notify = Cast<UAnimNotify>(Type->GetDefaultObject());
	const UAnimNotifyState* State = Cast<UAnimNotifyState>(Type->GetDefaultObject());
	if (!(Notify && Notify->CanBePlaced(Montage)) && !(State && State->CanBePlaced(Montage)))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("InvalidType", "该通知不支持当前蒙太奇。"));
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("Add", "添加蒙太奇通知"));
	Montage->Modify();
	const float Span = State ? FMath::Min(0.1f, Montage->GetPlayLength()) : 0.f;
	const float Start = FMath::Clamp(Snap(Time), 0.f, Montage->GetPlayLength() - Span);
	Track = ResolveTrack(Track, Start);
	FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
	Event.Guid = FGuid::NewGuid();
	Event.TrackIndex = Track;
	Event.Notify = Notify ? NewObject<UAnimNotify>(Montage, Type, NAME_None, RF_Transactional) : nullptr;
	Event.NotifyStateClass = State ? NewObject<UAnimNotifyState>(Montage, Type, NAME_None, RF_Transactional) : nullptr;
	Event.NotifyName = FName(*(Notify ? Event.Notify->GetNotifyName() : Event.NotifyStateClass->GetNotifyName()));
	Event.TriggerWeightThreshold = Notify ? Notify->GetDefaultTriggerWeightThreshold() : State->GetDefaultTriggerWeightThreshold();
	Relink(Montage, Event, Start, Span);
	Selected = Event.Guid;
	if (Notify) Event.Notify->OnAnimNotifyCreatedInEditor(Event);
	else Event.NotifyStateClass->OnAnimNotifyCreatedInEditor(Event);
	PublishChanges();
}

void SWcSkillTimeline::DeleteSelected()
{
	if (!FindSelected() || !TrackEditable(FindSelected()->TrackIndex)) return;
	const FScopedTransaction Transaction(LOCTEXT("Delete", "删除蒙太奇通知"));
	Source->Modify();
	const FGuid Guid = Selected;
	Select(FGuid());
	Source->Notifies.RemoveAll([Guid](const FAnimNotifyEvent& Event) { return Event.Guid == Guid; });
	PublishChanges();
}

void SWcSkillTimeline::SetTiming(float Start, float Duration, int32 Track)
{
	FAnimNotifyEvent* Event = FindSelected();
	if (!Event || !TrackEditable(Event->TrackIndex) || !TrackEditable(Track) || !Source->AnimNotifyTracks.IsValidIndex(Track) ||
		!FMath::IsFinite(Start) || !FMath::IsFinite(Duration)) return;
	const float MaxTime = Source->GetPlayLength();
	Duration = Event->NotifyStateClass ? FMath::Clamp(Duration, MinStateSeconds, MaxTime) : 0.f;
	Start = FMath::Clamp(Start, 0.f, MaxTime - Duration);
	if (Event->TrackIndex == Track && FMath::IsNearlyEqual(Start, Event->GetTime()) &&
		FMath::IsNearlyEqual(Duration, Event->GetDuration())) return;

	const FScopedTransaction Transaction(LOCTEXT("Change", "调整蒙太奇通知"));
	Source->Modify();
	Event->TrackIndex = ResolveTrack(Track, Start, Event->Guid);
	Relink(Source.Get(), *Event, Start, Duration);
	PublishChanges();
}


void SWcSkillTimeline::UpdateDrag(float Time, int32 Row)
{
	if (!CanEdit() || Selected != Original.Guid) return;
	if (FMath::IsNearlyEqual(Time, GrabTime) && Row == Original.Row)
	{
		Pending = Original;
		Viewport.Pin()->ScrubTo(Drag == EDrag::End ? Original.End : Original.Start);
		return;
	}
	const float Delta = Time - GrabTime;
	const float Span = Original.End - Original.Start;
	if (Drag == EDrag::Move)
	{
		Pending.Start = FMath::IsNearlyZero(Delta) ? Original.Start : FMath::Clamp(Snap(Original.Start + Delta), 0.f, Length - Span);
		Pending.End = Pending.Start + Span;
		Pending.Row = TrackEditable(Row - NotifyBase) ? Row : Original.Row;
	}
	else if (Drag == EDrag::Start)
	{
		Pending.Start = FMath::Clamp(Snap(Original.Start + Delta), 0.f, Original.End - MinStateSeconds);
	}
	else if (Drag == EDrag::End)
	{
		Pending.End = FMath::Clamp(Snap(Original.End + Delta), Original.Start + MinStateSeconds, Length);
	}
	Viewport.Pin()->ScrubTo(Drag == EDrag::End ? Pending.End : Pending.Start);
}

void SWcSkillTimeline::CommitDrag()
{
	if (Drag == EDrag::None || Drag == EDrag::Scrub || Selected != Original.Guid) return;
	Drag = EDrag::None;
	if (Pending.Row == Original.Row && Pending.Start == Original.Start && Pending.End == Original.End) return;
	const auto* Current = FindSelected();
	if (!Current || Current->GetTime() != Original.Start || Current->GetTime() + Current->GetDuration() != Original.End ||
		Current->TrackIndex + NotifyBase != Original.Row) return;
	if (bCopyDrag)
	{
		if (Pending.Row != Original.Row || Pending.Start != Original.Start)
			CloneNotify(*Current, Pending.Start, Pending.Row - NotifyBase);
	}
	else SetTiming(Pending.Start, Pending.End - Pending.Start, Pending.Row - NotifyBase);
}

void SWcSkillTimeline::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	Pan.Reset();
	if (Drag != EDrag::None && Drag != EDrag::Scrub)
		UpdateDrag(GrabTime, Original.Row);
	Drag = EDrag::None;
	SLeafWidget::OnMouseCaptureLost(Event);
}

FReply SWcSkillTimeline::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (HasMouseCapture() && Event.GetKey() == EKeys::Escape)
	{
		if (Pan.IsSet()) Offset = Pan->InitialOffset;
		return FReply::Handled().ReleaseMouseCapture();
	}
	if (!HasMouseCapture() && Event.GetKey() == EKeys::Delete && FindSelected())
	{
		DeleteSelected();
		return FReply::Handled();
	}
	if (!HasMouseCapture() && Viewport.IsValid() && Length > 0.f)
	{
		const FKey Key = Event.GetKey();
		if (Event.IsControlDown())
		{
			if (Key == EKeys::C) CopySelected();
			else if (Key == EKeys::V) Paste(Viewport.Pin()->GetPosition(), ActiveTrack);
			else if (Key == EKeys::D) DuplicateSelected();
			else if (GEditor && (Key == EKeys::Z || Key == EKeys::Y))
			{
				if (Key == EKeys::Y || Event.IsShiftDown()) GEditor->RedoTransaction();
				else GEditor->UndoTransaction();
			}
			else return FReply::Unhandled();
			return FReply::Handled();
		}
		if (Key == EKeys::SpaceBar)
		{
			if (!Event.IsRepeat()) Viewport.Pin()->TogglePlayback();
		}
		else if (Key == EKeys::Left || Key == EKeys::Right) StepFrame(Key == EKeys::Right ? 1 : -1);
		else if (Key == EKeys::Home) JumpTo(0.f);
		else if (Key == EKeys::End) JumpTo(Length);
		else if (Key == EKeys::F) FocusSelection();
		else return FReply::Unhandled();
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SWcSkillTimeline::FillPicker(FMenuBuilder& Menu, UClass* Base, float Time, int32 Track)
{
	FClassViewerInitializationOptions Options;
	Options.Mode = EClassViewerMode::ClassPicker;
	Options.NameTypeToDisplay = EClassViewerNameTypeToDisplay::DisplayName;
	Options.ClassFilters.Add(MakeShared<FWcNotifyFilter>(Base));
	auto& Module = FModuleManager::LoadModuleChecked<FClassViewerModule>("ClassViewer");
	auto Picker = Module.CreateClassViewer(Options, FOnClassPicked::CreateSPLambda(this,
		[this, Time, Track, Asset = Source](UClass* Type)
		{
			FSlateApplication::Get().DismissAllMenus();
			if (!IsValid(Type)) return;
			if (Track == INDEX_NONE) SetFavorite(Type->GetPathName(), true);
			else if (Source == Asset) AddNotify(Type, Time, Track);
		}));
	Menu.AddWidget(SNew(SBox).WidthOverride(330).HeightOverride(380)[Picker], FText::GetEmpty(), true);
}

void SWcSkillTimeline::ShowMenu(const FPointerEvent& Event, float Time, int32 Track)
{
	FMenuBuilder Menu(true, nullptr);
	if (TrackEditable(Track))
	{
		Menu.BeginSection("NotifyActions", LOCTEXT("NotifyActions", "通知"));
		Menu.AddSubMenu(LOCTEXT("Instant", "添加通知 (AnimNotify)"), FText::GetEmpty(),
			FNewMenuDelegate::CreateSP(this, &SWcSkillTimeline::FillPicker, UAnimNotify::StaticClass(), Time, Track));
		Menu.AddSubMenu(LOCTEXT("State", "添加持续通知 (AnimNotifyState)"), FText::GetEmpty(),
			FNewMenuDelegate::CreateSP(this, &SWcSkillTimeline::FillPicker, UAnimNotifyState::StaticClass(), Time, Track));
		if (const auto* EventToEdit = FindSelected())
		{
			if (UClass* Type = NotifyType(*EventToEdit))
			{
				const FString Path = Type->GetPathName();
				const bool bMarked = IsFavorite(Path);
				Menu.AddMenuEntry(bMarked ? LOCTEXT("Unmark", "取消常用") : LOCTEXT("Mark", "标记为常用"),
					Type->GetDisplayNameText(), FSlateIcon(),
					FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::SetFavorite, Path, !bMarked)));
			}
			Menu.AddMenuEntry(LOCTEXT("Copy", "复制通知    Ctrl+C"), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::CopySelected)));
			Menu.AddMenuEntry(LOCTEXT("Duplicate", "创建副本    Ctrl+D"), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::DuplicateSelected)));
			Menu.AddMenuEntry(LOCTEXT("Remove", "删除选中通知"), FText::GetEmpty(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::DeleteSelected)));
		}
		if (NotifyClipboard.IsValid())
			Menu.AddMenuEntry(LOCTEXT("Paste", "粘贴到此处    Ctrl+V"), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::Paste, Time, Track)));
		Menu.EndSection();
	}
	AddTrackMenu(Menu, Track);
	FSlateApplication::Get().PushMenu(SharedThis(this), FWidgetPath(), Menu.MakeWidget(),
		Event.GetScreenSpacePosition(), FPopupTransitionEffect::ContextMenu);
}

void SWcSkillTimeline::UpdateDetails()
{
	if (!Details) return;
	const FAnimNotifyEvent* Event = FindSelected();
	UObject* Object = nullptr;
	if (Event)
	{
		Object = Event->Notify ? static_cast<UObject*>(Event->Notify.Get()) : Event->NotifyStateClass.Get();
	}
	if (DetailsObject.Get() != Object || DetailsObject.IsStale())
	{
		if (Object) Object->SetFlags(RF_Transactional);
		DetailsObject = Object;
		Details->SetObject(Object);
	}
}

void SWcSkillTimeline::OnDetailsEdited(const FPropertyChangedEvent&)
{
	if (CanEdit() && FindSelected() && DetailsObject.IsValid())
	{
		PublishChanges();
	}
}

TOptional<float> SWcSkillTimeline::TimingValue(ETimingField Field) const
{
	const auto* Event = FindSelected();
	if (!Event) return {};
	const float Seconds = Field == ETimingField::Start ? Event->GetTime() :
		Field == ETimingField::End ? Event->GetTime() + Event->GetDuration() : Event->GetDuration();
	return bTimingFrames ? float(Seconds * FramesPerSecond()) : Seconds;
}

void SWcSkillTimeline::CommitTiming(ETimingField Field, float Value)
{
	const auto* Event = FindSelected();
	if (!Event || !TrackEditable(Event->TrackIndex) || !FMath::IsFinite(Value)) return;
	auto Hint = [](const FText& Text)
	{
		FNotificationInfo Info(Text);
		Info.ExpireDuration = 2.5f;
		FSlateNotificationManager::Get().AddNotification(Info);
	};
	if (bTimingFrames) Value = float(Value / FramesPerSecond());
	const float Start = Event->GetTime();
	const float Limit = Source->GetPlayLength();
	const float OldDuration = Event->GetDuration();
	if (Field == ETimingField::Start)
	{
		// 手填起点优先于旧时长。拖动整个通知仍由 SetTiming 保持原有长度。
		const float NewStart = FMath::Clamp(Value, 0.f, FMath::Max(0.f, Limit - (Event->NotifyStateClass ? MinStateSeconds : 0.f)));
		if (!FMath::IsNearlyEqual(NewStart, Value, 0.00005f))
			Hint(LOCTEXT("StartLimit", "开始时间超出可用范围，已调整到最近的有效位置。"));
		else if (NewStart + OldDuration > Limit + 0.00005f)
			Hint(LOCTEXT("ShortenAtEnd", "已应用新起点，通知时长缩短至蒙太奇末尾。"));
		SetTiming(NewStart, FMath::Min(OldDuration, Limit - NewStart), Event->TrackIndex);
	}
	else if (Event->NotifyStateClass)
	{
		// 修改结束或持续时间时固定起点，避免超过蒙太奇末尾时整段向前移动。
		const float Duration = Field == ETimingField::End ? Value - Start : Value;
		if (Duration < MinStateSeconds - 0.00005f)
		{
			Hint(LOCTEXT("MinDuration", "结束时间须比开始时间至少晚 0.001 秒，已保留原窗口。"));
			return;
		}
		if (Start + Duration > Limit + 0.00005f)
			Hint(LOCTEXT("EndLimit", "已限制到蒙太奇末尾。如需延长通知，请将起点提前。"));
		SetTiming(Start, FMath::Clamp(Duration, MinStateSeconds, FMath::Max(MinStateSeconds, Limit - Start)), Event->TrackIndex);
	}
	// 发布修改后通知数组可能已重排，按 GUID 重新取值。
	if (const auto* Updated = FindSelected())
	{
		const float Boundary = Updated->GetTime() + (Field == ETimingField::Start ? 0.f : Updated->GetDuration());
		if (Boundary < Offset || Boundary > Offset + Length / Zoom) JumpTo(Boundary);
	}
}

TSharedRef<SWidget> SWcSkillTimeline::MakeDetailsPanel()
{
	FDetailsViewArgs Args;
	Args.bAllowSearch = true;
	Args.bUpdatesFromSelection = false;
	Args.bLockable = false;
	Args.bHideSelectionTip = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
	Details->OnFinishedChangingProperties().AddSP(this, &SWcSkillTimeline::OnDetailsEdited);
	UpdateDetails();

	auto Unit = [this](bool bFrames, FText Label)
	{
		return SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.IsChecked_Lambda([this, bFrames] { return bTimingFrames == bFrames ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, bFrames](ECheckBoxState) { bTimingFrames = bFrames; })
			.ToolTipText(LOCTEXT("UnitHint", "按蒙太奇采样帧率换算，切换单位不会改动通知。"))
			[SNew(STextBlock).Text(Label)];
	};
	auto Field = [this](ETimingField Kind, FText Label, FText Tip)
	{
		auto Input = SNew(SNumericEntryBox<float>).MinValue(0.f).MaxFractionalDigits(4)
			.Value_Lambda([this, Kind] { return TimingValue(Kind); })
			.OnValueCommitted_Lambda([this, Kind](float Value, ETextCommit::Type Commit)
			{
				// 失焦也会提交四位小数的显示值，不能因此改写原始帧时间。
				const auto Current = TimingValue(Kind);
				if (Commit != ETextCommit::OnCleared && Current.IsSet() &&
					!FMath::IsNearlyEqual(Current.GetValue(), Value, 0.00005f))
					CommitTiming(Kind, Value);
			});
		TimingInputs[static_cast<int32>(Kind)] = Input;
		return SNew(SVerticalBox)
			.Visibility_Lambda([this, Kind]
			{
				const auto* Event = FindSelected();
				return Event && (Kind == ETimingField::Start || Event->NotifyStateClass) ? EVisibility::Visible : EVisibility::Collapsed;
			})
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ContentPadding(FMargin(2, 2)).HAlign(HAlign_Center).Text(Label).ToolTipText(Tip)
				.OnClicked_Lambda([this, Kind]
				{
					if (const auto* Event = FindSelected())
					{
						if (Kind == ETimingField::Duration) FocusSelection();
						else JumpTo(Kind == ETimingField::Start ? Event->GetTime() : Event->GetTime() + Event->GetDuration());
					}
					return FReply::Handled().SetUserFocus(SharedThis(this));
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				Input
			];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 6, 6, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock).AutoWrapText(true).Font(FAppStyle::GetFontStyle("BoldFont"))
				.Text_Lambda([this]
				{
					if (Source.IsValid() && Source->HasParentAsset()) return LOCTEXT("Inherited", "请在父蒙太奇中编辑通知。");
					const auto* Event = FindSelected();
					return Event ? NotifyDisplayName(*Event) : LOCTEXT("Hint", "选中时间轴上的通知以编辑属性");
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SHorizontalBox)
				.Visibility_Lambda([this] { return FindSelected() ? EVisibility::Visible : EVisibility::Collapsed; })
				+ SHorizontalBox::Slot().AutoWidth()[Unit(false, LOCTEXT("Seconds", "秒"))]
				+ SHorizontalBox::Slot().AutoWidth()[Unit(true, LOCTEXT("Frames", "帧"))]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 0, 4, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(2, 0)
			[Field(ETimingField::Start, LOCTEXT("Start", "开始"), LOCTEXT("GoStart", "点击跳到开始位置。修改起点时保留时长，超出动画末尾会缩短时长。"))]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(2, 0)
			[Field(ETimingField::Duration, LOCTEXT("Length", "持续"), LOCTEXT("FocusSpan", "点击聚焦此通知 (F)。修改时长保持开始位置不变。"))]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(2, 0)
			[Field(ETimingField::End, LOCTEXT("End", "结束"), LOCTEXT("GoEnd", "点击跳到结束位置。修改结束位置保持开始位置不变。"))]
		]
		+ SVerticalBox::Slot().FillHeight(1).Padding(4, 0)
		[Details.ToSharedRef()]
		+ SVerticalBox::Slot().AutoHeight().Padding(4, 3)
		[
			SNew(SHorizontalBox)
			.Visibility_Lambda([this] { return CanEdit() && FindSelected() ? EVisibility::Visible : EVisibility::Collapsed; })
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SButton).Text(LOCTEXT("Locate", "聚焦通知")).HAlign(HAlign_Center)
				.ToolTipText(LOCTEXT("LocateTip", "缩放时间轴并跳到通知开始位置 (F)"))
				.OnClicked_Lambda([this] { FocusSelection(); return FReply::Handled().SetUserFocus(SharedThis(this)); })
			]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(4, 0)
			[
				SNew(SButton).Text(LOCTEXT("DuplicateButton", "创建副本")).HAlign(HAlign_Center)
				.ToolTipText(LOCTEXT("DuplicateTip", "复制选中的通知 (Ctrl+D)"))
				.OnClicked_Lambda([this] { DuplicateSelected(); return FReply::Handled().SetUserFocus(SharedThis(this)); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)
			[
				SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(4)
				.ToolTipText(LOCTEXT("DeleteButton", "删除选中通知 (Delete)"))
				.OnClicked_Lambda([this] { DeleteSelected(); return FReply::Handled(); })
				[SNew(SImage).Image(FAppStyle::GetBrush("Icons.Delete"))]
			]
		];
}

#undef LOCTEXT_NAMESPACE
