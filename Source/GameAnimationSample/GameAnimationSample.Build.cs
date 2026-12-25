// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class GameAnimationSample : ModuleRules
{
	public GameAnimationSample(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayAbilities", "GameplayTasks", "GameplayTags" });

		PublicDependencyModuleNames.Add("MotionWarping");
		PublicDependencyModuleNames.Add("Niagara");
		PublicDependencyModuleNames.Add("UMG");
		PrivateDependencyModuleNames.Add("PhysicsCore");
		PrivateDependencyModuleNames.Add("AnimGraphRuntime");

		// Runtime debugging UI is compiled out of Shipping and dedicated-server targets.
        bool bWithRuntimeImGui = Target.Configuration != UnrealTargetConfiguration.Shipping
            && Target.Type != TargetType.Server;
        PublicDefinitions.Add("WITH_RUNTIME_IMGUI=" + (bWithRuntimeImGui ? "1" : "0"));
        if (bWithRuntimeImGui)
        {
            PrivateDependencyModuleNames.Add("ImGui");
        }

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
