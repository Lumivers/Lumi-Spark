#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "LSGameUserSettings.generated.h"

/**
 * 项目自定义用户设置 (ULSGameUserSettings)
 * 扩展 UE 原生 UGameUserSettings，统一持久化并应用显示分辨率、屏占比、抗锯齿、动态模糊、
 * 画面品质、鼠标灵敏度与主音量，避免打包端与运行时配置割裂。
 */
UCLASS(Config = GameUserSettings, configdonotcheckdefaults)
class LUMI_SPARK_API ULSGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	ULSGameUserSettings(const FObjectInitializer& ObjectInitializer);

	static constexpr int32 CurrentCustomSettingsVersion = 2;

	/** 获取项目扩展用户设置单例 */
	UFUNCTION(BlueprintPure, Category = "Settings")
	static ULSGameUserSettings* GetLSGameUserSettings();

	virtual void SetToDefaults() override;
	virtual void LoadSettings(bool bForceReload = false) override;
	virtual void ApplyNonResolutionSettings() override;

	/** 从设置界面或初始化流程统一应用并落盘全部设置（编辑器 PIE 下安全跳过窗口分辨率修改） */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void ApplyUserSettingsFromUI(bool bIsInEditor);

	/** 仅应用音频与渲染控制台变量（供启动与热切换复用） */
	void ApplyRuntimeAudioAndCVars(bool bAllowRenderCVars);

	/** 恢复项目推荐默认设置（真 4K/桌面原生、100% 屏占比、TSR 配合 Lumen、关闭动态模糊） */
	UFUNCTION(BlueprintCallable, Category = "Settings")
	void ResetProjectDefaults();

	/** 获取可用显示器分辨率列表（自动过滤超出当前桌面分辨率的条目并排序去重） */
	UFUNCTION(BlueprintPure, Category = "Settings|Display")
	static TArray<FIntPoint> GetAvailableScreenResolutions();

	/** 整体画质预设（0=低, 1=中, 2=高, 3=极高；独立保留当前屏占比不被覆盖） */
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetGraphicsQualityPreset(int32 PresetLevel);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetGraphicsQualityPreset() const;

	// ─── 扩展属性访问器 ───
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetScreenPercentageValue(float NewPercentage);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	float GetScreenPercentageValue() const { return ScreenPercentage; }

	/** 抗锯齿模式：0=关闭, 1=FXAA, 2=TAA, 4=TSR */
	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetAntiAliasingMethod(int32 NewMethod);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	int32 GetAntiAliasingMethod() const { return AntiAliasingMethod; }

	UFUNCTION(BlueprintCallable, Category = "Settings|Graphics")
	void SetMotionBlurEnabled(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Settings|Graphics")
	bool IsMotionBlurEnabled() const { return bMotionBlurEnabled; }

	UFUNCTION(BlueprintCallable, Category = "Settings|Controls")
	void SetMouseSensitivity(float NewSensitivity);

	UFUNCTION(BlueprintPure, Category = "Settings|Controls")
	float GetMouseSensitivity() const { return MouseSensitivity; }

	UFUNCTION(BlueprintCallable, Category = "Settings|Controls")
	void SetADSSensitivityMultiplier(float NewMultiplier);

	UFUNCTION(BlueprintPure, Category = "Settings|Controls")
	float GetADSSensitivityMultiplier() const { return ADSSensitivityMultiplier; }

	UFUNCTION(BlueprintCallable, Category = "Settings|Audio")
	void SetMasterVolume(float NewVolume);

	UFUNCTION(BlueprintPure, Category = "Settings|Audio")
	float GetMasterVolume() const { return MasterVolume; }

protected:
	void MigrateLegacySettingsIfNeeded();

	/** 自定义配置版本号，用于将早期 DPI 未感知残留配置（如 2194x1234 / sg.ResolutionQuality=0）自动升级为清晰默认项 */
	UPROPERTY(Config)
	int32 CustomSettingsVersion = 0;

	/** 内部渲染比例（50% ~ 125%，步长 5%） */
	UPROPERTY(Config)
	float ScreenPercentage = 100.0f;

	/** 抗锯齿算法（0=关闭, 1=FXAA, 2=TAA, 4=TSR） */
	UPROPERTY(Config)
	int32 AntiAliasingMethod = 4;

	/** 是否开启动态模糊 */
	UPROPERTY(Config)
	bool bMotionBlurEnabled = false;

	/** 鼠标基础视角灵敏度倍率（0.2 ~ 3.0） */
	UPROPERTY(Config)
	float MouseSensitivity = 1.0f;

	/** 右键开镜灵敏度倍率（0.2 ~ 1.5） */
	UPROPERTY(Config)
	float ADSSensitivityMultiplier = 0.6f;

	/** 全局主音量（0.0 ~ 1.0） */
	UPROPERTY(Config)
	float MasterVolume = 1.0f;
};
