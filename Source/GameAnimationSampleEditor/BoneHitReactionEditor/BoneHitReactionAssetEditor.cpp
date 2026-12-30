#include "BoneHitReactionAssetEditor.h"

#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionConfig.h"
#include "SBoneHitPanel.h"
#include "Toolkits/AssetEditorToolkit.h"
#include "Widgets/Docking/SDockTab.h"

class FWcBoneHitReactionToolkit final : public FAssetEditorToolkit
{
public:
	void Open(UWcBoneHitReactionConfig* Config, TSharedPtr<IToolkitHost> Host)
	{
		Asset = Config;
		auto Layout = FTabManager::NewLayout("WcBoneHit_Config_v1")
			->AddArea(FTabManager::NewPrimaryArea()->Split(
				FTabManager::NewStack()->AddTab(TabId, ETabState::OpenedTab)->SetHideTabWell(true)));
		InitAssetEditor(EToolkitMode::Standalone, Host, GetToolkitFName(), Layout, true, true, Config);
	}

	virtual FName GetToolkitFName() const override { return TEXT("WcBoneHitReactionEditor"); }
	virtual FText GetBaseToolkitName() const override { return FText::FromString(TEXT("骨骼受击编辑器")); }
	virtual FString GetWorldCentricTabPrefix() const override { return TEXT("骨骼受击"); }
	virtual FLinearColor GetWorldCentricTabColorScale() const override { return FLinearColor(0.08f, 0.52f, 0.63f); }
	virtual void RegisterTabSpawners(const TSharedRef<FTabManager>& Manager) override
	{
		FAssetEditorToolkit::RegisterTabSpawners(Manager);
		Manager->RegisterTabSpawner(TabId, FOnSpawnTab::CreateSP(this, &FWcBoneHitReactionToolkit::Spawn)).SetDisplayName(GetBaseToolkitName());
	}
	virtual void UnregisterTabSpawners(const TSharedRef<FTabManager>& Manager) override
	{
		Manager->UnregisterTabSpawner(TabId);
		FAssetEditorToolkit::UnregisterTabSpawners(Manager);
	}

private:
	inline static const FName TabId{TEXT("WcBoneHitReaction.Preview")};
	TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
	{
		return SNew(SDockTab)[SNew(SBoneHitPanel, Asset.Get())];
	}
	TWeakObjectPtr<UWcBoneHitReactionConfig> Asset;
};

UClass* FAssetTypeActions_BoneHitReaction::GetSupportedClass() const
{
	return UWcBoneHitReactionConfig::StaticClass();
}

void FAssetTypeActions_BoneHitReaction::OpenAssetEditor(const TArray<UObject*>& Objects, TSharedPtr<IToolkitHost> Host)
{
	for (UObject* Object : Objects)
	{
		if (auto* Config = Cast<UWcBoneHitReactionConfig>(Object)) MakeShared<FWcBoneHitReactionToolkit>()->Open(Config, Host);
	}
}
