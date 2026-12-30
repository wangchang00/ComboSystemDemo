#pragma once

#include "AssetTypeActions_Base.h"

class FAssetTypeActions_BoneHitReaction final : public FAssetTypeActions_Base
{
public:
	explicit FAssetTypeActions_BoneHitReaction(uint32 InCategory) : Category(InCategory) {}
	virtual FText GetName() const override { return FText::FromString(TEXT("骨骼受击配置")); }
	virtual FColor GetTypeColor() const override { return FColor(38, 163, 184); }
	virtual UClass* GetSupportedClass() const override;
	virtual uint32 GetCategories() override { return Category; }
	virtual void OpenAssetEditor(const TArray<UObject*>& Objects, TSharedPtr<IToolkitHost> Host) override;

private:
	uint32 Category;
};
