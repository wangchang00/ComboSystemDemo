#include "SWcSkillTimeline.h"

#include "SWcSkillViewport.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillNotifyFavorites"

namespace
{
	constexpr const TCHAR* FavoritesSection = TEXT("WcSkillEditor.NotifyFavorites");
	constexpr const TCHAR* FavoritesKey = TEXT("Classes");
	FSimpleMulticastDelegate FavoritesChanged;

	TArray<FString> ReadFavorites()
	{
		TArray<FString> Paths;
		GConfig->GetArray(FavoritesSection, FavoritesKey, Paths, GEditorPerProjectIni);
		return Paths;
	}

	UClass* ResolveNotifyClass(const FString& Path)
	{
		UClass* Type = FSoftClassPath(Path).TryLoadClass<UObject>();
		if (!IsValid(Type) || Type->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) return nullptr;
		return Type->IsChildOf(UAnimNotify::StaticClass()) || Type->IsChildOf(UAnimNotifyState::StaticClass()) ? Type : nullptr;
	}
}

UClass* SWcSkillTimeline::NotifyType(const FAnimNotifyEvent& Event)
{
	if (IsValid(Event.Notify)) return Event.Notify->GetClass();
	if (IsValid(Event.NotifyStateClass)) return Event.NotifyStateClass->GetClass();
	return nullptr;
}

FText SWcSkillTimeline::NotifyDisplayName(const FAnimNotifyEvent& Event)
{
	// 骨架命名通知没有 UObject，保留其事件名。显示名称不会写入运行时标识。
	if (const UClass* Type = NotifyType(Event)) return Type->GetDisplayNameText();
	return FText::FromName(Event.NotifyName);
}

bool SWcSkillTimeline::IsFavorite(const FString& Path) const
{
	return ReadFavorites().Contains(Path);
}

void SWcSkillTimeline::SetFavorite(FString Path, bool bEnabled)
{
	TArray<FString> Paths = ReadFavorites();
	if (bEnabled) Paths.AddUnique(Path);
	else Paths.Remove(Path);
	GConfig->SetArray(FavoritesSection, FavoritesKey, Paths, GEditorPerProjectIni);
	GConfig->Flush(false, GEditorPerProjectIni);
	FavoritesChanged.Broadcast();
}

void SWcSkillTimeline::RefreshFavorites()
{
	if (!FavoriteRows || !bShowFavorites) return;
	FavoriteRows->ClearChildren();
	const TArray<FString> Paths = ReadFavorites();
	if (Paths.IsEmpty())
	{
		FavoriteRows->AddSlot().AutoHeight().Padding(6, 12)
		[
			SNew(STextBlock).AutoWrapText(true)
			.Text(LOCTEXT("Empty", "右键时间轴上的通知，选择“标记为常用”，或在上方选择通知类型。"))
		];
	}

	for (const FString& Path : Paths)
	{
		const UClass* Type = ResolveNotifyClass(Path);
		const FText Name = Type ? Type->GetDisplayNameText() :
			FText::Format(LOCTEXT("Missing", "未找到 {0}"), FText::FromString(FSoftClassPath(Path).GetAssetName()));
		const bool bState = Type && Type->IsChildOf(UAnimNotifyState::StaticClass());
		FavoriteRows->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SButton)
				.IsEnabled_Lambda([this, bAvailable = Type != nullptr] { return bAvailable && TrackEditable(ActiveTrack); })
				.ToolTipText(FText::FromString(Path))
				.OnClicked_Lambda([this, Path]
				{
					const auto View = Viewport.Pin();
					if (View && TrackEditable(ActiveTrack))
					{
						if (UClass* Class = ResolveNotifyClass(Path))
						{
							View->ScrubTo(View->GetPosition());
							AddNotify(Class, View->GetPosition(), ActiveTrack);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[SNew(STextBlock).AutoWrapText(true).Text(Name)]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Text(bState ? LOCTEXT("State", "持续通知") : LOCTEXT("Instant", "瞬时通知"))
						.ColorAndOpacity(bState ? FLinearColor(0.28f, 0.85f, 0.62f) : FLinearColor(1.f, 0.65f, 0.25f))
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0, 0, 0)
			[
				SNew(SButton).Text(LOCTEXT("Remove", "移除"))
				.ToolTipText(LOCTEXT("RemoveHint", "从常用列表移除，保留蒙太奇中的通知。"))
				.OnClicked_Lambda([this, Path] { SetFavorite(Path, false); return FReply::Handled(); })
			]
		];
	}
}

void SWcSkillTimeline::FillFavoritePicker(FMenuBuilder& Menu, UClass* Base)
{
	FillPicker(Menu, Base, 0.f, INDEX_NONE);
}

TSharedRef<SWidget> SWcSkillTimeline::MakeSidebar()
{
	FavoritesChanged.AddSP(this, &SWcSkillTimeline::RefreshFavorites);
	auto Tab = [this](FText Label, bool bFavorites)
	{
		return SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.HAlign(HAlign_Center)
			.IsChecked_Lambda([this, bFavorites] { return bShowFavorites == bFavorites ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, bFavorites](ECheckBoxState)
			{
				bShowFavorites = bFavorites;
				RefreshFavorites();
			})
			[SNew(STextBlock).Text(Label)];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)[Tab(LOCTEXT("Details", "属性"), false)]
			+ SHorizontalBox::Slot().FillWidth(1)[Tab(LOCTEXT("Favorites", "常用 Notify"), true)]
		]
		+ SVerticalBox::Slot().FillHeight(1)
		[
			SNew(SWidgetSwitcher).WidgetIndex_Lambda([this] { return bShowFavorites ? 1 : 0; })
			+ SWidgetSwitcher::Slot()[MakeDetailsPanel()]
			+ SWidgetSwitcher::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(6)
				[
					SNew(SComboButton)
					.ButtonContent()[SNew(STextBlock).Text(LOCTEXT("Mark", "+ 标记常用通知"))]
					.OnGetMenuContent_Lambda([this]() -> TSharedRef<SWidget>
					{
						FMenuBuilder Menu(true, nullptr);
						Menu.AddSubMenu(LOCTEXT("AddInstant", "AnimNotify"), FText(),
							FNewMenuDelegate::CreateSP(this, &SWcSkillTimeline::FillFavoritePicker, UAnimNotify::StaticClass()));
						Menu.AddSubMenu(LOCTEXT("AddState", "AnimNotifyState"), FText(),
							FNewMenuDelegate::CreateSP(this, &SWcSkillTimeline::FillFavoritePicker, UAnimNotifyState::StaticClass()));
						return Menu.MakeWidget();
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(6, 0, 6, 6)
				[
					SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
					{
						if (!TrackEditable(ActiveTrack)) return LOCTEXT("TargetNeeded", "请选择可编辑的通知轨道。");
						return FText::Format(LOCTEXT("Target", "点击添加到轨道 {0} 的播放指针处"),
							FText::FromName(Source->AnimNotifyTracks.IsValidIndex(ActiveTrack) ?
								Source->AnimNotifyTracks[ActiveTrack].TrackName : FName(TEXT("1"))));
					})
				]
				+ SVerticalBox::Slot().FillHeight(1).Padding(6, 0)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()[SAssignNew(FavoriteRows, SVerticalBox)]
				]
			]
		];
}

#undef LOCTEXT_NAMESPACE
