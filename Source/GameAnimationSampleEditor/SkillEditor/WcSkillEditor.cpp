#include "WcSkillEditor.h"
#include "SWcSkillViewport.h"
#include "SWcSkillTimeline.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Images/SImage.h"

#include "Animation/AnimMontage.h"
#include "Blueprint/BlueprintSupport.h"
#include "ContentBrowserMenuContexts.h"
#include "Editor.h"
#include "Engine/Blueprint.h"
#include "FileHelpers.h"
#include "Framework/Application/SlateApplication.h"
#include "GameAnimationSample/GAS/WcGameplayAbility.h"
#include "GameAnimationSample/GAS/WcGameplayAbility_PlayMontage.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Styling/AppStyle.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillEditor"

namespace WcSkillEditor
{
	static TMap<TWeakObjectPtr<UBlueprint>, TWeakPtr<SWindow>> Windows;

	// 蓝图编译会替换默认对象，每次从当前生成类读取技能配置。
	static const UWcGameplayAbility* GetSkill(const UBlueprint* Blueprint)
	{
		if (!IsValid(Blueprint) || !IsValid(Blueprint->GeneratedClass) ||
			!Blueprint->GeneratedClass->IsChildOf(UWcGameplayAbility::StaticClass()))
		{
			return nullptr;
		}
		return Blueprint->GeneratedClass->GetDefaultObject<UWcGameplayAbility>();
	}

	static FReply OpenAsset(UObject* Asset)
	{
		if (GEditor && IsValid(Asset))
		{
			GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
		}
		return FReply::Handled();
	}

	TSharedRef<SWidget> CreateContent(UBlueprint* Blueprint)
	{
		const TStrongObjectPtr<UBlueprint> SkillBP(Blueprint);
		auto GetMontage = [SkillBP]() -> UAnimMontage*
		{
			const UWcGameplayAbility* Skill = GetSkill(SkillBP.Get());
			return Skill ? Skill->PreviewMontage.Get() : nullptr;
		};

		TSharedRef<SWcSkillViewport> Viewport = SNew(SWcSkillViewport)
			.Montage_Lambda(GetMontage)
			.PlayRate_Lambda([SkillBP]
			{
				const auto* Skill = Cast<UWcGameplayAbility_PlayMontage>(GetSkill(SkillBP.Get()));
				return Skill ? Skill->PlayRate : 1.f;
			});
		TSharedRef<SWcSkillTimeline> Timeline = SNew(SWcSkillTimeline).Viewport(Viewport);
		auto Browse = [](TFunction<UObject*()> Asset, FText Tip)
		{
			return SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton").ContentPadding(3)
				.ToolTipText(Tip)
				.IsEnabled_Lambda([Asset] { return IsValid(Asset()); })
				.OnClicked_Lambda([Asset]
				{
					UObject* Object = Asset();
					if (GEditor && IsValid(Object)) GEditor->SyncBrowserToObjects(TArray<UObject*>{Object});
					return FReply::Handled();
				})
				[SNew(SImage).Image(FAppStyle::GetBrush("Icons.Find"))];
		};
		auto Sidebar = SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(4)[Timeline->MakeSidebar()];
		return SNew(SBorder).Padding(4)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
			[
				SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(6, 4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(SImage).Image(FAppStyle::GetBrush("ClassIcon.Blueprint"))]
					+ SHorizontalBox::Slot().AutoWidth().MaxWidth(200.f).VAlign(VAlign_Center)
					[
						SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ToolTipText_Lambda([SkillBP] { return FText::Format(LOCTEXT("OpenBlueprintTip", "打开技能蓝图\n{0}"), FText::FromString(GetPathNameSafe(SkillBP.Get()))); })
						.OnClicked_Lambda([SkillBP] { return OpenAsset(SkillBP.Get()); })
						[
							SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont"))
							.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
							.Text_Lambda([SkillBP] { return FText::FromString(GetNameSafe(SkillBP.Get())); })
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[Browse([SkillBP] { return SkillBP.Get(); }, LOCTEXT("FindBP", "在内容浏览器中定位技能蓝图"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(14, 0, 0, 0)
					[SNew(SImage).Image(FAppStyle::GetBrush("ClassIcon.AnimMontage"))]
					+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Left).VAlign(VAlign_Center)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
						[
							SNew(SButton).ButtonStyle(FAppStyle::Get(), "SimpleButton")
							.IsEnabled_Lambda([GetMontage] { return IsValid(GetMontage()); })
							.ToolTipText_Lambda([GetMontage] { return FText::Format(LOCTEXT("OpenMontageTip", "打开蒙太奇\n{0}"), FText::FromString(GetPathNameSafe(GetMontage()))); })
							.OnClicked_Lambda([GetMontage] { return OpenAsset(GetMontage()); })
							[
								SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
								.ColorAndOpacity(FLinearColor(0.36f, 0.72f, 1.f))
								.Text_Lambda([GetMontage]
								{
									const auto* Montage = GetMontage();
									if (!IsValid(Montage)) return LOCTEXT("NoMontage", "请在技能蓝图中设置预览蒙太奇");
									return FText::FromString(Montage->GetName() + (Montage->GetOutermost()->IsDirty() ? TEXT(" *") : TEXT("")));
								})
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[Browse(GetMontage, LOCTEXT("FindMontage", "在内容浏览器中定位蒙太奇"))]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SButton).ContentPadding(FMargin(8, 3))
						.Text_Lambda([GetMontage]
						{
							const auto* Montage = GetMontage();
							return IsValid(Montage) && !Montage->GetOutermost()->IsDirty()
								? LOCTEXT("Saved", "已保存") : LOCTEXT("SaveMontage", "保存蒙太奇");
						})
						.ToolTipText(LOCTEXT("SaveTip", "仅保存当前蒙太奇的修改"))
						.IsEnabled_Lambda([GetMontage]
						{
							UAnimMontage* Montage = GetMontage();
							return IsValid(Montage) && Montage->GetOutermost()->IsDirty();
						})
						.OnClicked_Lambda([GetMontage]
						{
							if (UAnimMontage* Montage = GetMontage())
							{
								FEditorFileUtils::PromptForCheckoutAndSave({Montage->GetOutermost()}, true, false);
							}
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 2, 0)
					[
						SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
						.ToolTipText(LOCTEXT("ToggleSidebar", "展开或收起右侧通知属性和常用通知"))
						.IsChecked_Lambda([Sidebar] { return Sidebar->GetVisibility() == EVisibility::Collapsed ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
						.OnCheckStateChanged_Lambda([Sidebar](ECheckBoxState State)
						{
							Sidebar->SetVisibility(State == ECheckBoxState::Checked ? EVisibility::Visible : EVisibility::Collapsed);
						})
						[SNew(STextBlock).Text(LOCTEXT("Sidebar", "通知面板"))]
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SSplitter).Orientation(Orient_Vertical)
				+ SSplitter::Slot().Value(0.66f).MinSize(180.f)
				[
					SNew(SSplitter)
					+ SSplitter::Slot().Value(0.72f).MinSize(420.f)
					[Viewport]
					+ SSplitter::Slot().Value(0.28f).MinSize(240.f)
					[Sidebar]
				]
				+ SSplitter::Slot().Value(0.34f).MinSize(148.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(6, 4)
						[Timeline->MakeToolbar()]
					]
					+ SVerticalBox::Slot().FillHeight(1)
					[Timeline]
				]
			]
		];
	}

	static void Open(const FAssetData& AssetData)
	{
		UBlueprint* Blueprint = Cast<UBlueprint>(AssetData.GetAsset());
		if (!GetSkill(Blueprint))
		{
			FMessageDialog::Open(EAppMsgType::Ok, LOCTEXT("InvalidSkill", "无法读取技能默认值，请检查蓝图父类及编译状态。"));
			return;
		}

		if (TSharedPtr<SWindow> Existing = Windows.FindRef(Blueprint).Pin())
		{
			Existing->Restore();
			Existing->BringToFront();
			return;
		}

		TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(LOCTEXT("Title", "Wc 技能编辑器"))
			.ClientSize(FVector2D(1100, 800))
			.MinWidth(880).MinHeight(580)
			[
				CreateContent(Blueprint)
			];

		Windows.Add(Blueprint, Window);
		Window->SetOnWindowClosed(FOnWindowClosed::CreateLambda([Key = TWeakObjectPtr<UBlueprint>(Blueprint)](const TSharedRef<SWindow>&)
		{
			Windows.Remove(Key);
		}));
		FSlateApplication::Get().AddWindow(Window);
	}

	void RegisterMenu()
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.Blueprint");
		Menu->FindOrAddSection("GetAssetActions").AddDynamicEntry("WcSkillActions",
			FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& Section)
		{
			const auto* Context = Section.FindContext<UContentBrowserAssetContextMenuContext>();
			if (!Context || Context->SelectedAssets.Num() != 1)
			{
				return;
			}

			const FAssetData& Asset = Context->SelectedAssets[0];
			FString ParentPath;
			if (!Asset.GetTagValue(FBlueprintTags::NativeParentClassPath, ParentPath))
			{
				return;
			}
			const UClass* Parent = FSoftClassPath(FPackageName::ExportTextPathToObjectPath(ParentPath)).ResolveClass();
			if (Parent && Parent->IsChildOf(UWcGameplayAbility::StaticClass()))
			{
				Section.AddMenuEntry("OpenWcSkillEditor", LOCTEXT("Open", "打开 Wc 技能编辑器"),
					LOCTEXT("Tooltip", "在 3D 视口中预览技能蒙太奇。"),
					FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.AnimMontage"),
					FUIAction(FExecuteAction::CreateLambda([Asset] { Open(Asset); })));
			}
		}));
	}

	void CloseWindows()
	{
		SWcSkillTimeline::ClearClipboard();
		for (const auto& Pair : Windows)
		{
			if (TSharedPtr<SWindow> Window = Pair.Value.Pin())
			{
				Window->SetOnWindowClosed(FOnWindowClosed());
				Window->RequestDestroyWindow();
			}
		}
		Windows.Reset();
	}
}

#undef LOCTEXT_NAMESPACE
