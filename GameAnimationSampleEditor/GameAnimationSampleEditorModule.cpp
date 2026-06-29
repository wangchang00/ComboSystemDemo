// Fill out your copyright notice in the Description page of Project Settings.


#include "Modules/ModuleManager.h"

#include "AssetToolsModule.h"
#include "AssetTypeActions_ComboSystemAsset.h"
#include "ComboSystemGraphNodeDetailCustomization.h"
#include "IAssetTools.h"
#include "PropertyEditorModule.h"

class FGameAnimationSampleEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>("AssetTools").Get();
		ComboAssetCategory = AssetTools.RegisterAdvancedAssetCategory(TEXT("GameAnimationSample"), NSLOCTEXT("ComboSystem", "AssetCategory", "Game Animation Sample"));

		RegisterAssetTypeAction(AssetTools, MakeShared<FAssetTypeActions_ComboSystemAsset>(ComboAssetCategory));

		FPropertyEditorModule& PropertyEditorModule = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		PropertyEditorModule.RegisterCustomClassLayout(TEXT("ComboSystemGraphNode"), FOnGetDetailCustomizationInstance::CreateStatic(&FComboSystemGraphNodeDetailCustomization::MakeInstance));
		PropertyEditorModule.RegisterCustomClassLayout(TEXT("ComboSystemGraphEntryNode"), FOnGetDetailCustomizationInstance::CreateStatic(&FComboSystemGraphNodeDetailCustomization::MakeInstance));
		PropertyEditorModule.NotifyCustomizationModuleChanged();
	}

	virtual void ShutdownModule() override
	{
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

		if (FModuleManager::Get().IsModuleLoaded("PropertyEditor"))
		{
			FPropertyEditorModule& PropertyEditorModule = FModuleManager::GetModuleChecked<FPropertyEditorModule>("PropertyEditor");
			PropertyEditorModule.UnregisterCustomClassLayout(TEXT("ComboSystemGraphNode"));
			PropertyEditorModule.UnregisterCustomClassLayout(TEXT("ComboSystemGraphEntryNode"));
		}
	}

private:
	void RegisterAssetTypeAction(IAssetTools& AssetTools, const TSharedRef<IAssetTypeActions>& Action)
	{
		AssetTools.RegisterAssetTypeActions(Action);
		RegisteredAssetTypeActions.Add(Action);
	}

	EAssetTypeCategories::Type ComboAssetCategory = EAssetTypeCategories::Misc;
	TArray<TSharedPtr<IAssetTypeActions>> RegisteredAssetTypeActions;
};

IMPLEMENT_MODULE(FGameAnimationSampleEditorModule, GameAnimationSampleEditor)
