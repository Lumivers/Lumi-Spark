#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LSSettingsWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class ULSGameUserSettings;
class ULSSettingsWidget;
class UScrollBox;
class USlider;
class UTextBlock;
class UVerticalBox;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLSSettingsClosed);

/** 设置界面的离散选项回调类型 */
UENUM()
enum class ELSSettingsProxyAction : uint8
{
	WindowMode,
	ResolutionStep,
	VSync,
	FrameRateLimit,
	QualityPreset,
	AntiAliasing,
	MotionBlur
};

/**
 * 设置界面动态按钮代理 (ULSSettingsButtonProxy)
 * 避免为每个分段选项与步进按钮手写重复的 UFUNCTION 回调
 */
UCLASS()
class LUMI_SPARK_API ULSSettingsButtonProxy : public UObject
{
	GENERATED_BODY()

public:
	void InitProxy(ULSSettingsWidget* InOwner, ELSSettingsProxyAction InAction, int32 InValue);

	UFUNCTION()
	void HandleClicked();

private:
	TWeakObjectPtr<ULSSettingsWidget> OwnerWidget;
	ELSSettingsProxyAction ActionKind = ELSSettingsProxyAction::WindowMode;
	int32 Value = 0;
};

/**
 * 通用游戏设置界面 (ULSSettingsWidget)
 * 纯 C++ UMG 构建，可同时嵌入主菜单标题页与局内 Esc 暂停菜单。
 * 支持显示模式、分辨率、渲染比例、抗锯齿、动态模糊、画质预设、鼠标灵敏度与主音量的读取、预览与保存。
 */
UCLASS()
class LUMI_SPARK_API ULSSettingsWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULSSettingsWidget(const FObjectInitializer& ObjectInitializer);

	/** 打开或显示面板时从 ULSGameUserSettings 同步最新配置到草稿状态 */
	UFUNCTION(BlueprintCallable, Category = "Settings|UI")
	void RefreshFromSettings();

	/** 由动态按钮代理统一派发的选项修改 */
	void HandleOptionAction(ELSSettingsProxyAction ActionKind, int32 Value);

	/** 关闭设置面板并通知宿主菜单 */
	UFUNCTION(BlueprintCallable, Category = "Settings|UI")
	void CloseSettingsPanel();

	UPROPERTY(BlueprintAssignable, Category = "Settings|UI")
	FOnLSSettingsClosed OnSettingsClosed;

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildSettingsWidgetTree();
	void AddSectionTitle(UVerticalBox* ParentBox, const FText& TitleText);
	UBorder* CreateSectionCard(UVerticalBox* ParentBox, const FText& SectionTitle, UVerticalBox*& OutContentBox);

	void AddSegmentedRow(
		UVerticalBox* ParentBox,
		const FText& LabelText,
		ELSSettingsProxyAction ActionKind,
		const TArray<TPair<FText, int32>>& Options,
		TArray<TPair<TObjectPtr<UButton>, int32>>& OutButtons,
		const FText& HintText = FText::GetEmpty());

	void AddResolutionStepperRow(UVerticalBox* ParentBox);

	void AddSliderRow(
		UVerticalBox* ParentBox,
		const FText& LabelText,
		float MinVal,
		float MaxVal,
		float StepSize,
		TObjectPtr<USlider>& OutSlider,
		TObjectPtr<UTextBlock>& OutValueText,
		const FText& HintText = FText::GetEmpty());

	UTextBlock* CreateTextBlock(const FText& Text, int32 FontSize, const FLinearColor& Color, bool bAutoWrap = false);
	UButton* CreateActionButton(const FName& ButtonName, const FText& Label, const FLinearColor& BaseColor, int32 FontSize = 14, const FMargin& InPadding = FMargin(16.0f, 8.0f));
	void ApplyButtonColorStyle(UButton* Button, const FLinearColor& BaseColor, const FMargin& InPadding) const;
	void StyleSlider(USlider* Slider) const;

	void RefreshVisualState();
	void UpdateSegmentedGroupHighlight(const TArray<TPair<TObjectPtr<UButton>, int32>>& GroupButtons, int32 ActiveValue) const;
	void SetStatusMessage(const FText& Message, const FLinearColor& Color);
	void MarkPendingDirty();

	UFUNCTION()
	void HandleScreenPercentageChanged(float NewValue);

	UFUNCTION()
	void HandleMouseSensitivityChanged(float NewValue);

	UFUNCTION()
	void HandleADSSensitivityChanged(float NewValue);

	UFUNCTION()
	void HandleMasterVolumeChanged(float NewValue);

	UFUNCTION()
	void HandleResetDefaultsClicked();

	UFUNCTION()
	void HandleApplyClicked();

	UFUNCTION()
	void HandleCloseClicked();

private:
	// ─── 草稿态设置值（点击“应用并保存”后统一落盘生效） ───
	EWindowMode::Type PendingWindowMode = EWindowMode::WindowedFullscreen;
	TArray<FIntPoint> AvailableResolutions;
	int32 PendingResolutionIndex = 0;
	bool bPendingVSync = false;
	int32 PendingFrameRateLimit = 0;
	int32 PendingQualityPreset = 3;
	float PendingScreenPercentage = 100.0f;
	int32 PendingAntiAliasing = 4;
	bool bPendingMotionBlur = false;
	float PendingMouseSensitivity = 1.0f;
	float PendingADSSensitivity = 0.6f;
	float PendingMasterVolume = 1.0f;
	bool bIsRefreshingUI = false;

	// ─── 控件引用 ───
	TArray<TPair<TObjectPtr<UButton>, int32>> WindowModeButtons;
	TArray<TPair<TObjectPtr<UButton>, int32>> VSyncButtons;
	TArray<TPair<TObjectPtr<UButton>, int32>> FrameRateButtons;
	TArray<TPair<TObjectPtr<UButton>, int32>> QualityPresetButtons;
	TArray<TPair<TObjectPtr<UButton>, int32>> AntiAliasingButtons;
	TArray<TPair<TObjectPtr<UButton>, int32>> MotionBlurButtons;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResolutionValueText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> QualityCustomNoteText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USlider> ScreenPercentageSlider = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ScreenPercentageValueText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USlider> MouseSensitivitySlider = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MouseSensitivityValueText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USlider> ADSSensitivitySlider = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ADSSensitivityValueText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USlider> MasterVolumeSlider = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> MasterVolumeValueText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FooterStatusText = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULSSettingsButtonProxy>> ActionProxies;
};
