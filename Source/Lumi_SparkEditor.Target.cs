// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;
using System.Collections.Generic;

public class Lumi_SparkEditorTarget : TargetRules
{
	public Lumi_SparkEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.V5;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_4;
		// 兼容 VS 18 (MSVC 14.50+) 自带 <sanitizer/asan_interface.h> 导致的 UE 5.4 __has_feature 预处理报错
		bOverrideBuildEnvironment = true;
		GlobalDefinitions.Add("PLATFORM_HAS_ASAN_INCLUDE=0");
		ExtraModuleNames.Add("Lumi_Spark");
	}
}
