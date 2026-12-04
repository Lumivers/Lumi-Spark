// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.IO;

public class Lumi_Spark : ModuleRules
{
	public Lumi_Spark(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayTags", "UMG", "Slate", "SlateCore", "AnimGraphRuntime", "AIModule", "GameplayTasks", "NavigationSystem", "Niagara", "MoviePlayer", "RenderCore" });
		
		PublicIncludePaths.AddRange(new string[] {
			ModuleDirectory,
			Path.Combine(ModuleDirectory, "Core"),
			Path.Combine(ModuleDirectory, "Character"),
			Path.Combine(ModuleDirectory, "Enemy"),
			Path.Combine(ModuleDirectory, "Extraction")
		});
	}
}
