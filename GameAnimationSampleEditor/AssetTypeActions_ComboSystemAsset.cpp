// Fill out your copyright notice in the Description page of Project Settings.


#include "AssetTypeActions_ComboSystemAsset.h"

#include "ComboSystemAssetEditor.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"

FAssetTypeActions_ComboSystemAsset::FAssetTypeActions_ComboSystemAsset(EAssetTypeCategories::Type InAssetCategory)
	: AssetCategory(InAssetCategory)
{
}

FText FAssetTypeActions_ComboSystemAsset::GetName() const
{
	return NSLOCTEXT("AssetTypeActions", "AssetTypeActions_ComboSystemAsset", "Combo System");
}

FColor FAssetTypeActions_ComboSystemAsset::GetTypeColor() const
{
	return FColor(46, 92, 184);
}

UClass* FAssetTypeActions_ComboSystemAsset::GetSupportedClass() const
{
	return UComboSystemAsset::StaticClass();
}

uint32 FAssetTypeActions_ComboSystemAsset::GetCategories()
{
	return AssetCategory;
}

void FAssetTypeActions_ComboSystemAsset::OpenAssetEditor(const TArray<UObject*>& InObjects, TSharedPtr<IToolkitHost> EditWithinLevelEditor)
{
	for (UObject* Object : InObjects)
	{
		if (UComboSystemAsset* ComboAsset = Cast<UComboSystemAsset>(Object))
		{
			const TSharedRef<FComboSystemAssetEditor> NewEditor = MakeShared<FComboSystemAssetEditor>();
			NewEditor->InitComboSystemAssetEditor(EToolkitMode::Standalone, EditWithinLevelEditor, ComboAsset);
		}
	}
}
