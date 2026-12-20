// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class GameAnimationSampleEditor : ModuleRules
{
	public GameAnimationSampleEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameAnimationSample"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ApplicationCore",
			"AdvancedPreviewScene",
			"ContentBrowser",
			"ClassViewer",
			"AssetTools",
			"EditorFramework",
			"GraphEditor",
			"GameplayAbilities",
			"GameplayTags",
			"ImGui",
			"InputCore",
			"LevelEditor",
			"PropertyEditor",
			"Slate",
			"SlateCore",
			"ToolMenus",
			"UnrealEd"
		});
	}
}
