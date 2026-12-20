#include "SWcSkillTimeline.h"

#include "SWcSkillViewport.h"
#include "Algo/Count.h"
#include "Animation/AnimMontage.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Images/SImage.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillTimelineTools"

double SWcSkillTimeline::FramesPerSecond() const
{
	const FFrameRate Rate = Source.IsValid() ? Source->GetSamplingFrameRate() : FFrameRate(30, 1);
	return Rate.IsValid() && Rate.AsDecimal() > 0.0 ? Rate.AsDecimal() : 30.0;
}

float SWcSkillTimeline::Snap(float Time) const
{
	if (!bSnap && !FSlateApplication::Get().GetModifierKeys().IsShiftDown()) return Time;
	if (Time >= Length) return Length;
	const double FPS = FramesPerSecond();
	return FMath::Clamp(static_cast<float>(FMath::RoundToDouble(Time * FPS) / FPS), 0.f, Length);
}

void SWcSkillTimeline::JumpTo(float Time)
{
	const auto View = Viewport.Pin();
	if (!View || Length <= 0.f) return;
	Time = FMath::Clamp(Time, 0.f, Length);
	View->ScrubTo(Time);
	const float Span = Length / Zoom;
	if (Time < Offset || Time > Offset + Span)
		Offset = FMath::Clamp(Time - Span * 0.5f, 0.f, Length - Span);
}

void SWcSkillTimeline::StepFrame(int32 Direction)
{
	const auto View = Viewport.Pin();
	if (!View || !Source.IsValid()) return;
	const double FPS = FramesPerSecond();
	const double Frame = View->GetPosition() * FPS;
	// 从两帧之间前进或后退时，先落到该方向的相邻帧。
	const double Nearest = FMath::RoundToDouble(Frame);
	const double Current = FMath::IsNearlyEqual(Frame, Nearest, 0.0001) ? Nearest : Frame;
	const double Next = Direction > 0 ? FMath::FloorToDouble(Current) + 1 : FMath::CeilToDouble(Current) - 1;
	JumpTo(Next / FPS);
}

void SWcSkillTimeline::FocusSelection()
{
	if (const FAnimNotifyEvent* Event = FindSelected())
	{
		const float Span = FMath::Max(Event->GetDuration() * 2.f, float(8.0 / FramesPerSecond()));
		Zoom = FMath::Clamp(Length / Span, 1.f, 64.f);
		Offset = FMath::Clamp(Event->GetTime() + (Event->GetDuration() - Length / Zoom) * 0.5f, 0.f, Length - Length / Zoom);
		RevealRow = NotifyBase + Event->TrackIndex;
		JumpTo(Event->GetTime());
	}
}

TSharedRef<SWidget> SWcSkillTimeline::MakeToolbar()
{
	auto Bar = SNew(SHorizontalBox);
	const auto Preview = Viewport.Pin();
	auto Button = [this, Bar](TAttribute<const FSlateBrush*> Icon, FText Tip, TFunction<void()> Action)
	{
		Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), "Animation.PlayControlsButton").ContentPadding(2).ToolTipText(Tip)
			.IsEnabled_Lambda([this] { return Length > 0.f; })
			.OnClicked_Lambda([this, Action]
			{
				Action();
				return FReply::Handled().SetUserFocus(SharedThis(this));
			})
			[SNew(SImage).Image(Icon)]
		];
	};
	Button(FAppStyle::GetBrush("Animation.Backward_End"), LOCTEXT("Home", "首帧 (Home)"), [this] { JumpTo(0.f); });
	Button(FAppStyle::GetBrush("Animation.Backward_Step"), LOCTEXT("Prev", "上一帧 (←)"), [this] { StepFrame(-1); });
	if (Preview)
	{
		Button(TAttribute<const FSlateBrush*>::CreateLambda([Preview]
		{
			return FAppStyle::GetBrush(Preview->IsPlaying() ? "Animation.Pause" : "Animation.Forward");
		}), LOCTEXT("Toggle", "播放 / 暂停 (空格)"), [Preview] { Preview->TogglePlayback(); });
	}
	Button(FAppStyle::GetBrush("Animation.Forward_Step"), LOCTEXT("Next", "下一帧 (→)"), [this] { StepFrame(1); });
	Button(FAppStyle::GetBrush("Animation.Forward_End"), LOCTEXT("End", "末帧 (End)"), [this] { JumpTo(Length); });
	if (Preview)
	{
		Bar->AddSlot().FillWidth(1).VAlign(VAlign_Center)[Preview->MakePlaybackControls()];
	}
	Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)
	[
		SNew(SCheckBox)
		.IsChecked_Lambda([this] { return bSnap ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
		{
			bSnap = State == ECheckBoxState::Checked;
			FSlateApplication::Get().SetKeyboardFocus(SharedThis(this));
		})
		.ToolTipText(LOCTEXT("SnapTip", "拖动时间指针和通知时吸附到帧。按住 Shift 可临时启用。"))
		[SNew(STextBlock).Text(LOCTEXT("Snap", "帧吸附"))]
	];
	// 窄窗口优先给播放滑块留出可拖动的空间。
	auto WideOnly = [this]
	{
		return GetCachedGeometry().GetLocalSize().X >= 800.f ? EVisibility::Visible : EVisibility::Collapsed;
	};
	Bar->AddSlot().AutoWidth().VAlign(VAlign_Center)
	[
		SNew(STextBlock).Visibility_Lambda(WideOnly).Text_Lambda([this]
		{
			const auto View = Viewport.Pin();
			if (!View || !Source.IsValid()) return FText::GetEmpty();
			const double FPS = FramesPerSecond();
			return FText::FromString(FString::Printf(TEXT("%d / %d 帧  %g fps"),
				FMath::RoundToInt32(View->GetPosition() * FPS), FMath::RoundToInt32(Length * FPS), FPS));
		})
	];
	Bar->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
	[
		SNew(STextBlock).Visibility_Lambda(WideOnly).Text(LOCTEXT("Shortcuts", "快捷键"))
		.ToolTipText(LOCTEXT("Help", "单击时间轴后使用\n空格：播放 / 暂停    ← →：逐帧    Home / End：首尾\nF：聚焦通知    Shift：帧吸附    Alt + 拖动：复制\nCtrl+C / V：复制 / 粘贴    Ctrl+D：创建副本\nDelete：删除    Ctrl+Z / Y：撤销 / 重做    Esc：取消拖动\n右键轨道名称管理轨道"))
	];
	Bar->AddSlot().AutoWidth()
	[
		SNew(SButton).ContentPadding(FMargin(6, 2)).Text(LOCTEXT("NewTrack", "+ 通知轨道"))
		.IsEnabled(this, &SWcSkillTimeline::CanEdit)
		.OnClicked_Lambda([this]
		{
			if (CanEdit()) InsertTrack(Source->AnimNotifyTracks.Num());
			return FReply::Handled().SetUserFocus(SharedThis(this));
		})
	];
	return Bar;
}

bool SWcSkillTimeline::TrackHidden(int32 Track) const
{
	return Source.IsValid() && Source->AnimNotifyTracks.IsValidIndex(Track) &&
		HiddenTracks.Contains(Source->AnimNotifyTracks[Track].TrackName);
}

bool SWcSkillTimeline::TrackEditable(int32 Track) const
{
	if (!CanEdit()) return false;
	const auto& Tracks = Source->AnimNotifyTracks;
	if (Tracks.IsEmpty()) return Track == 0;
	return Tracks.IsValidIndex(Track) && !TrackHidden(Track) && !LockedTracks.Contains(Tracks[Track].TrackName);
}

FName SWcSkillTimeline::NewTrackName() const
{
	int32 Number = 1;
	FName Name;
	do
	{
		Name = FName(*FString::FromInt(Number++));
	} while (LockedTracks.Contains(Name) || HiddenTracks.Contains(Name) ||
		Source->AnimNotifyTracks.ContainsByPredicate([Name](const FAnimNotifyTrack& T) { return T.TrackName == Name; }));
	return Name;
}

int32 SWcSkillTimeline::ResolveTrack(int32 Preferred, float Start, FGuid Ignore)
{
	// 在调用方的事务内避开同起点冲突，防止 UE 刷新缓存时将通知移入锁定或隐藏的轨道。
	auto& Tracks = Source->AnimNotifyTracks;
	for (int32 Index = 0; Index < Tracks.Num(); ++Index)
	{
		const int32 Candidate = (Preferred + Index) % Tracks.Num();
		if (!TrackEditable(Candidate)) continue;
		if (!Source->Notifies.ContainsByPredicate([=](const FAnimNotifyEvent& Event)
		{
			return Event.TrackIndex == Candidate && (!Ignore.IsValid() || Event.Guid != Ignore) &&
				FMath::IsNearlyEqual(Event.GetTime(), Start);
		})) return Candidate;
	}
	return Tracks.Emplace(NewTrackName(), FLinearColor::White);
}

void SWcSkillTimeline::InsertTrack(int32 Index)
{
	if (!CanEdit() || Index < 0 || Index > Source->AnimNotifyTracks.Num()) return;
	auto& Tracks = Source->AnimNotifyTracks;
	const FScopedTransaction Transaction(LOCTEXT("Insert", "新增通知轨道"));
	Source->Modify();
	Tracks.Insert(FAnimNotifyTrack(NewTrackName(), FLinearColor::White), Index);
	for (auto& Event : Source->Notifies)
		if (Event.TrackIndex >= Index) ++Event.TrackIndex;
	Select(FGuid());
	ActiveTrack = Index;
	PublishChanges();
	RevealRow = NotifyBase + Index;
}

void SWcSkillTimeline::RemoveTrack(int32 Index)
{
	if (!TrackEditable(Index) || Source->AnimNotifyTracks.Num() <= 1) return;
	const int32 Count = Algo::CountIf(Source->Notifies, [Index](const auto& E) { return E.TrackIndex == Index; });
	if (Count && FMessageDialog::Open(EAppMsgType::YesNo, FText::Format(
		LOCTEXT("Confirm", "删除轨道“{0}”及其中的 {1} 个通知？"), FText::FromName(Source->AnimNotifyTracks[Index].TrackName), Count)) != EAppReturnType::Yes)
		return;
	const FScopedTransaction Transaction(LOCTEXT("Remove", "删除通知轨道"));
	Source->Modify();
	Source->Notifies.RemoveAll([Index](const auto& E) { return E.TrackIndex == Index; });
	Source->AnimNotifyTracks.RemoveAt(Index);
	for (auto& Event : Source->Notifies)
		if (Event.TrackIndex > Index) --Event.TrackIndex;
	PublishChanges();
}

void SWcSkillTimeline::MoveTrack(int32 Index, int32 Direction)
{
	const int32 Other = Index + Direction;
	if (!TrackEditable(Index) || !TrackEditable(Other)) return;
	const FScopedTransaction Transaction(LOCTEXT("Reorder", "移动通知轨道"));
	Source->Modify();
	Source->AnimNotifyTracks.Swap(Index, Other);
	for (auto& Event : Source->Notifies)
	{
		if (Event.TrackIndex == Index) Event.TrackIndex = Other;
		else if (Event.TrackIndex == Other) Event.TrackIndex = Index;
	}
	ActiveTrack = Other;
	PublishChanges();
}

void SWcSkillTimeline::RenameTrack(int32 Index, FName Name)
{
	if (!TrackEditable(Index) || !Source->AnimNotifyTracks.IsValidIndex(Index) || Name.IsNone()) return;
	auto& Tracks = Source->AnimNotifyTracks;
	if (Tracks[Index].TrackName == Name) return;
	if (Tracks.ContainsByPredicate([Name](const auto& T) { return T.TrackName == Name; }))
	{
		FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("Duplicate", "该轨道名已存在。"));
		return;
	}
	const FScopedTransaction Transaction(LOCTEXT("Rename", "重命名通知轨道"));
	Source->Modify();
	Tracks[Index].TrackName = Name;
	PublishChanges();
}

void SWcSkillTimeline::AddTrackMenu(FMenuBuilder& Menu, int32 Index)
{
	if (!CanEdit() || !Source->AnimNotifyTracks.IsValidIndex(Index)) return;
	const FName Name = Source->AnimNotifyTracks[Index].TrackName;
	Menu.BeginSection("Tracks", LOCTEXT("Tracks", "通知轨道"));
	Menu.AddMenuEntry(LOCTEXT("InsertBelow", "在下方插入轨道"), FText(), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::InsertTrack, Index + 1)));
	auto Toggle = [this, Name](TSet<FName>& Values)
	{
		if (Values.Contains(Name)) Values.Remove(Name);
		else Values.Add(Name);
		Select(FGuid());
	};
	Menu.AddMenuEntry(LockedTracks.Contains(Name) ? LOCTEXT("Unlock", "解锁轨道") : LOCTEXT("Lock", "锁定轨道"), FText(), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Toggle] { Toggle(LockedTracks); })));
	Menu.AddMenuEntry(TrackHidden(Index) ? LOCTEXT("Show", "显示通知") : LOCTEXT("Hide", "隐藏通知"),
		LOCTEXT("Local", "仅影响当前窗口，保留轨道标题以便恢复。"), FSlateIcon(),
		FUIAction(FExecuteAction::CreateSPLambda(this, [this, Toggle] { Toggle(HiddenTracks); })));
	if (TrackEditable(Index))
	{
		Menu.AddWidget(SNew(SBox).WidthOverride(180)
		[
			SNew(SEditableTextBox).Text(FText::FromName(Name)).SelectAllTextWhenFocused(true)
			.OnTextCommitted_Lambda([Weak = TWeakPtr<SWcSkillTimeline>(SharedThis(this)), Index](const FText& Text, ETextCommit::Type Commit)
			{
				const auto Owner = Weak.Pin();
				if (!Owner || Commit != ETextCommit::OnEnter) return;
				const FString NewName = Text.ToString().TrimStartAndEnd();
				if (NewName.IsEmpty() || NewName.Len() >= NAME_SIZE) return;
				Owner->RenameTrack(Index, FName(*NewName));
				FSlateApplication::Get().DismissAllMenus();
			})
		], LOCTEXT("TrackName", "名称 (Enter)"));
		if (TrackEditable(Index - 1))
			Menu.AddMenuEntry(LOCTEXT("Up", "上移轨道"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::MoveTrack, Index, -1)));
		if (TrackEditable(Index + 1))
			Menu.AddMenuEntry(LOCTEXT("Down", "下移轨道"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::MoveTrack, Index, 1)));
		Menu.AddSubMenu(LOCTEXT("Color", "轨道颜色"), FText(), FNewMenuDelegate::CreateSPLambda(this, [this, Index](FMenuBuilder& Colors)
		{
			for (const auto& Pair : TArray<TPair<FString, FLinearColor>>{
				{TEXT("默认"), FLinearColor::White}, {TEXT("蓝"), FLinearColor(0.1f,0.4f,1.f)}, {TEXT("绿"), FLinearColor(0.1f,0.8f,0.3f)},
				{TEXT("橙"), FLinearColor(1.f,0.35f,0.05f)}, {TEXT("紫"), FLinearColor(0.6f,0.2f,1.f)}})
			{
				Colors.AddMenuEntry(FText::FromString(Pair.Key), FText(), FSlateIcon(), FUIAction(
					FExecuteAction::CreateSPLambda(this, [this, Index, Color = Pair.Value]
					{
						if (!TrackEditable(Index) || !Source->AnimNotifyTracks.IsValidIndex(Index)) return;
						const FScopedTransaction Transaction(LOCTEXT("SetColor", "调整通知轨道颜色"));
						Source->Modify();
						Source->AnimNotifyTracks[Index].TrackColor = Color;
						PublishChanges();
					})));
			}
		}));
		if (Source->AnimNotifyTracks.Num() > 1)
			Menu.AddMenuEntry(LOCTEXT("DeleteTrack", "删除轨道"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SWcSkillTimeline::RemoveTrack, Index)));
	}
	Menu.EndSection();
}

#undef LOCTEXT_NAMESPACE
