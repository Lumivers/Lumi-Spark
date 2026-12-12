#include "Core/LSGameUserSettings.h"
#include "Algo/Sort.h"
#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetSystemLibrary.h"

namespace LSSettingsConstants
{
	static constexpr float MinScreenPercentage = 50.0f;
	static constexpr float MaxScreenPercentage = 125.0f;
	static constexpr float MinSensitivity = 0.2f;
	static constexpr float MaxSensitivity = 3.0f;
	static constexpr float MinADSMultiplier = 0.2f;
	static constexpr float MaxADSMultiplier = 1.5f;
}

ULSGameUserSettings::ULSGameUserSettings(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

ULSGameUserSettings* ULSGameUserSettings::GetLSGameUserSettings()
{
	return GEngine ? Cast<ULSGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void ULSGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	CustomSettingsVersion = CurrentCustomSettingsVersion;
	ScreenPercentage = 100.0f;
	AntiAliasingMethod = 4; // TSR（与 Lumen / VSM 配合最佳）
	bMotionBlurEnabled = false;
	MouseSensitivity = 1.0f;
	ADSSensitivityMultiplier = 0.6f;
	MasterVolume = 1.0f;

	// 默认关闭动态分辨率与自动低屏占比回退，直接按 100% 原生清晰度输出
	bUseDynamicResolution = false;
	bUseVSync = false;
	FrameRateLimit = 0.0f;
	ScalabilityQuality.SetFromSingleQualityLevel(3);
	ScalabilityQuality.ResolutionQuality = ScreenPercentage;
}

void ULSGameUserSettings::LoadSettings(bool bForceReload)
{
	Super::LoadSettings(bForceReload);
	MigrateLegacySettingsIfNeeded();
}

void ULSGameUserSettings::MigrateLegacySettingsIfNeeded()
{
	bool bNeedsSave = false;

	if (CustomSettingsVersion < 1)
	{
		ScreenPercentage = 100.0f;
		AntiAliasingMethod = 4;
		bMotionBlurEnabled = false;
		MouseSensitivity = 1.0f;
		ADSSensitivityMultiplier = 0.6f;
		MasterVolume = 1.0f;

		ScalabilityQuality.ResolutionQuality = ScreenPercentage;

		// 若旧配置是未启用 HighDPI 时留下的缩水无边框全屏尺寸（如 2194x1234），自动恢复为当前桌面原生尺寸
		if (!GIsEditor && GetFullscreenMode() == EWindowMode::WindowedFullscreen)
		{
			const FIntPoint DesktopRes = GetDesktopResolution();
			if (DesktopRes.X > 0 && DesktopRes.Y > 0 && (ResolutionSizeX != DesktopRes.X || ResolutionSizeY != DesktopRes.Y))
			{
				ResolutionSizeX = DesktopRes.X;
				ResolutionSizeY = DesktopRes.Y;
				LastUserConfirmedResolutionSizeX = DesktopRes.X;
				LastUserConfirmedResolutionSizeY = DesktopRes.Y;
			}
		}

		CustomSettingsVersion = CurrentCustomSettingsVersion;
		bNeedsSave = true;
	}
	else if (CustomSettingsVersion < CurrentCustomSettingsVersion)
	{
		// 恢复 Lumen 后将默认抗锯齿从 TAA 切换回与其更匹配的 TSR
		AntiAliasingMethod = 4;
		CustomSettingsVersion = CurrentCustomSettingsVersion;
		bNeedsSave = true;
	}

	ScreenPercentage = FMath::Clamp(ScreenPercentage, LSSettingsConstants::MinScreenPercentage, LSSettingsConstants::MaxScreenPercentage);
	MouseSensitivity = FMath::Clamp(MouseSensitivity, LSSettingsConstants::MinSensitivity, LSSettingsConstants::MaxSensitivity);
	ADSSensitivityMultiplier = FMath::Clamp(ADSSensitivityMultiplier, LSSettingsConstants::MinADSMultiplier, LSSettingsConstants::MaxADSMultiplier);
	MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);

	if (AntiAliasingMethod != 0 && AntiAliasingMethod != 1 && AntiAliasingMethod != 2 && AntiAliasingMethod != 4)
	{
		AntiAliasingMethod = 4;
	}

	// 防止 sg.ResolutionQuality=0 触发引擎默认 AutoScreenPercentage 降采样
	if (ScalabilityQuality.ResolutionQuality <= 0.0f)
	{
		ScalabilityQuality.ResolutionQuality = ScreenPercentage;
		bNeedsSave = true;
	}

	if (bNeedsSave && !GIsEditor)
	{
		SaveSettings();
	}
}

void ULSGameUserSettings::ApplyNonResolutionSettings()
{
	ScalabilityQuality.ResolutionQuality = ScreenPercentage;
	Super::ApplyNonResolutionSettings();
	ApplyRuntimeAudioAndCVars(!GIsEditor);
}

void ULSGameUserSettings::ApplyUserSettingsFromUI(bool bIsInEditor)
{
	ScalabilityQuality.ResolutionQuality = ScreenPercentage;

	if (!bIsInEditor)
	{
		ApplySettings(false);
		ApplyRuntimeAudioAndCVars(true);
	}
	else
	{
		// 在编辑器 PIE 中不修改桌面窗口分辨率，但允许即时预览画质预设、抗锯齿、屏占比、动态模糊与音频
		Super::ApplyNonResolutionSettings();
		ApplyRuntimeAudioAndCVars(true);
		SaveSettings();
	}
}

void ULSGameUserSettings::ApplyRuntimeAudioAndCVars(bool bAllowRenderCVars)
{
	if (GEngine)
	{
		if (FAudioDeviceHandle AudioDevice = GEngine->GetMainAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(FMath::Clamp(MasterVolume, 0.0f, 1.0f));
		}
	}

	if (!bAllowRenderCVars)
	{
		return;
	}

	// 使用 ECVF_SetByGameOverride 优先级，确保玩家设置可覆盖 DefaultEngine.ini 中的项目默认 CVar
	if (IConsoleVariable* ScreenPctCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
	{
		ScreenPctCVar->Set(ScreenPercentage, ECVF_SetByGameOverride);
	}

	if (IConsoleVariable* AACVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		AACVar->Set(AntiAliasingMethod, ECVF_SetByGameOverride);
	}

	if (IConsoleVariable* MBAmountCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlur.Amount")))
	{
		MBAmountCVar->Set(bMotionBlurEnabled ? -1.0f : 0.0f, ECVF_SetByGameOverride);
	}

	if (IConsoleVariable* MBQualityCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality")))
	{
		MBQualityCVar->Set(bMotionBlurEnabled ? 4 : 0, ECVF_SetByGameOverride);
	}
}

void ULSGameUserSettings::ResetProjectDefaults()
{
	const FIntPoint DesktopRes = GetDesktopResolution();
	SetToDefaults();
	SetFullscreenMode(EWindowMode::WindowedFullscreen);
	if (DesktopRes.X > 0 && DesktopRes.Y > 0)
	{
		SetScreenResolution(DesktopRes);
	}
}

TArray<FIntPoint> ULSGameUserSettings::GetAvailableScreenResolutions()
{
	TArray<FIntPoint> Results;

	TArray<FIntPoint> Supported;
	if (UKismetSystemLibrary::GetSupportedFullscreenResolutions(Supported))
	{
		for (const FIntPoint& Res : Supported)
		{
			if (Res.X >= 1280 && Res.Y >= 720)
			{
				Results.AddUnique(Res);
			}
		}
	}

	FIntPoint DesktopRes = FIntPoint::ZeroValue;
	if (const UGameUserSettings* BaseSettings = UGameUserSettings::GetGameUserSettings())
	{
		DesktopRes = BaseSettings->GetDesktopResolution();
	}

	const FIntPoint StandardPresets[] = {
		FIntPoint(1280, 720),
		FIntPoint(1600, 900),
		FIntPoint(1920, 1080),
		FIntPoint(2560, 1440),
		FIntPoint(2560, 1600),
		FIntPoint(3840, 2160)
	};

	for (const FIntPoint& Preset : StandardPresets)
	{
		if (DesktopRes.X <= 0 || DesktopRes.Y <= 0 || (Preset.X <= DesktopRes.X && Preset.Y <= DesktopRes.Y))
		{
			Results.AddUnique(Preset);
		}
	}

	if (DesktopRes.X > 0 && DesktopRes.Y > 0)
	{
		Results.AddUnique(DesktopRes);
	}

	Algo::Sort(Results, [](const FIntPoint& A, const FIntPoint& B)
	{
		const int64 AreaA = static_cast<int64>(A.X) * static_cast<int64>(A.Y);
		const int64 AreaB = static_cast<int64>(B.X) * static_cast<int64>(B.Y);
		if (AreaA != AreaB)
		{
			return AreaA < AreaB;
		}
		return A.X < B.X;
	});

	return Results;
}

void ULSGameUserSettings::SetGraphicsQualityPreset(int32 PresetLevel)
{
	const int32 ClampedPreset = FMath::Clamp(PresetLevel, 0, 3);
	const float PreservedScreenPct = ScreenPercentage;
	SetOverallScalabilityLevel(ClampedPreset);
	// 单独保留玩家的渲染比例选择，避免 SetOverallScalabilityLevel 把屏占比重置回 50/71/87
	ScalabilityQuality.ResolutionQuality = PreservedScreenPct;
}

int32 ULSGameUserSettings::GetGraphicsQualityPreset() const
{
	const int32 ViewDist = GetViewDistanceQuality();
	if (ViewDist == GetShadowQuality()
		&& ViewDist == GetAntiAliasingQuality()
		&& ViewDist == GetPostProcessingQuality()
		&& ViewDist == GetTextureQuality()
		&& ViewDist == GetVisualEffectQuality()
		&& ViewDist == GetShadingQuality())
	{
		return FMath::Clamp(ViewDist, 0, 3);
	}
	return -1;
}

void ULSGameUserSettings::SetScreenPercentageValue(float NewPercentage)
{
	const float Snapped = FMath::RoundToFloat(NewPercentage / 5.0f) * 5.0f;
	ScreenPercentage = FMath::Clamp(Snapped, LSSettingsConstants::MinScreenPercentage, LSSettingsConstants::MaxScreenPercentage);
	ScalabilityQuality.ResolutionQuality = ScreenPercentage;
}

void ULSGameUserSettings::SetAntiAliasingMethod(int32 NewMethod)
{
	if (NewMethod == 0 || NewMethod == 1 || NewMethod == 2 || NewMethod == 4)
	{
		AntiAliasingMethod = NewMethod;
	}
}

void ULSGameUserSettings::SetMotionBlurEnabled(bool bEnabled)
{
	bMotionBlurEnabled = bEnabled;
}

void ULSGameUserSettings::SetMouseSensitivity(float NewSensitivity)
{
	MouseSensitivity = FMath::Clamp(NewSensitivity, LSSettingsConstants::MinSensitivity, LSSettingsConstants::MaxSensitivity);
}

void ULSGameUserSettings::SetADSSensitivityMultiplier(float NewMultiplier)
{
	ADSSensitivityMultiplier = FMath::Clamp(NewMultiplier, LSSettingsConstants::MinADSMultiplier, LSSettingsConstants::MaxADSMultiplier);
}

void ULSGameUserSettings::SetMasterVolume(float NewVolume)
{
	MasterVolume = FMath::Clamp(NewVolume, 0.0f, 1.0f);
}
