// Fill out your copyright notice in the Description page of Project Settings.


#include "Modules/ModuleManager.h"

#include "AssetToolsModule.h"
#include "BoneHitReactionEditor/BoneHitReactionAssetEditor.h"
#include "ComboSkillEditor/AssetTypeActions_ComboSystemAsset.h"
#include "ComboSkillEditor/ComboSystemGraphNodeDetailCustomization.h"
#include "ComboSkillEditor/ComboSystemGraphNodeFactory.h"
#include "EdGraphUtilities.h"
#include "IAssetTools.h"
#include "PropertyEditorModule.h"
#include "SkillEditor/WcSkillEditor.h"
#include "ImGuiDebugConsole/ImGuiDebugConsoleWindow.h"
#include "ImGuiDebugConsole/HitDebugSubsystem.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "GameAnimationSampleEditor"


class FGameAnimationSampleEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UHitDebugSubsystem::InstallObservers();
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		ComboAssetCategory = AssetTools.RegisterAdvancedAssetCategory(TEXT("GameAnimationSample"), NSLOCTEXT("ComboSystem", "AssetCategory", "Game Animation Sample"));

		RegisterAssetTypeAction(AssetTools, MakeShared<FAssetTypeActions_ComboSystemAsset>(ComboAssetCategory));
		RegisterAssetTypeAction(AssetTools, MakeShared<FAssetTypeActions_BoneHitReaction>(ComboAssetCategory));
		GraphNodeFactory = MakeShared<FComboSystemGraphNodeFactory>();
		FEdGraphUtilities::RegisterVisualNodeFactory(GraphNodeFactory);

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FGameAnimationSampleEditorModule::RegisterMenus));

		FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyEditorModule.RegisterCustomClassLayout(TEXT("ComboSystemGraphNode"), FOnGetDetailCustomizationInstance::CreateStatic(&FComboSystemGraphNodeDetailCustomization::MakeInstance));
		PropertyEditorModule.RegisterCustomClassLayout(TEXT("ComboSystemGraphEntryNode"), FOnGetDetailCustomizationInstance::CreateStatic(&FComboSystemGraphNodeDetailCustomization::MakeInstance));
		PropertyEditorModule.RegisterCustomClassLayout(TEXT("ComboSystemGraphJumpNode"), FOnGetDetailCustomizationInstance::CreateStatic(&FComboSystemGraphNodeDetailCustomization::MakeInstance));
		PropertyEditorModule.NotifyCustomizationModuleChanged();
	}

	virtual void ShutdownModule() override
	{
		UHitDebugSubsystem::RemoveObservers();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		WcSkillEditor::CloseWindows();
		CloseProjectImGuiDebugConsole();

		if (FModuleManager::Get().IsModuleLoaded("AssetTools"))
		{
			IAssetTools& AssetTools = FModuleManager::GetModuleChecked<FAssetToolsModule>("AssetTools").Get();
			for (const TSharedPtr<IAssetTypeActions>& Action : RegisteredAssetTypeActions)
			{
				if (Action.IsValid())
				{
					AssetTools.UnregisterAssetTypeActions(Action.ToSharedRef());
				}
			}
		}

		RegisteredAssetTypeActions.Empty();
		if (GraphNodeFactory.IsValid())
		{
			FEdGraphUtilities::UnregisterVisualNodeFactory(GraphNodeFactory);
			GraphNodeFactory.Reset();
		}

		if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
		{
			FPropertyEditorModule& PropertyEditorModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
			PropertyEditorModule.UnregisterCustomClassLayout(TEXT("ComboSystemGraphNode"));
			PropertyEditorModule.UnregisterCustomClassLayout(TEXT("ComboSystemGraphEntryNode"));
			PropertyEditorModule.UnregisterCustomClassLayout(TEXT("ComboSystemGraphJumpNode"));
		}
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);
		WcSkillEditor::RegisterMenu();
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.User");
		if (!Toolbar)
		{
			return;
		}

		FToolMenuSection& Section = Toolbar->FindOrAddSection("ProjectDebugTools");
		Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			"OpenProjectImGuiDebugger",
			FUIAction(FExecuteAction::CreateStatic(&OpenProjectImGuiDebugConsole)),
			LOCTEXT("OpenProjectImGuiDebuggerLabel", "项目调试台"),
			LOCTEXT("OpenProjectImGuiDebuggerTooltip", "打开项目 ImGui 调试台。"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Debug")));
	}

	void RegisterAssetTypeAction(IAssetTools& AssetTools, const TSharedRef<IAssetTypeActions>& Action)
	{
		AssetTools.RegisterAssetTypeActions(Action);
		RegisteredAssetTypeActions.Add(Action);
	}

	EAssetTypeCategories::Type ComboAssetCategory = EAssetTypeCategories::Misc;
	TArray<TSharedPtr<IAssetTypeActions>> RegisteredAssetTypeActions;
	TSharedPtr<FComboSystemGraphNodeFactory> GraphNodeFactory;
};

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FGameAnimationSampleEditorModule, GameAnimationSampleEditor)
