// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class AshenRelay : ModuleRules
{
	public AshenRelay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"GameplayAbilities",
			"GameplayTags",
			"GameplayTasks",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"Json"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore" });

		PublicIncludePaths.AddRange(new string[] {
			"AshenRelay",
			"AshenRelay/Variant_Platforming",
			"AshenRelay/Variant_Platforming/Animation",
			"AshenRelay/Variant_Combat",
			"AshenRelay/Variant_Combat/AI",
			"AshenRelay/Variant_Combat/Animation",
			"AshenRelay/Variant_Combat/Gameplay",
			"AshenRelay/Variant_Combat/Interfaces",
			"AshenRelay/Variant_Combat/UI",
			"AshenRelay/Variant_SideScrolling",
			"AshenRelay/Variant_SideScrolling/AI",
			"AshenRelay/Variant_SideScrolling/Gameplay",
			"AshenRelay/Variant_SideScrolling/Interfaces",
			"AshenRelay/Variant_SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
