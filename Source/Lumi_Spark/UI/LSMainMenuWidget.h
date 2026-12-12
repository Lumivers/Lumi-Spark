#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Extraction/LSExtractionTypes.h"
#include "LSMainMenuWidget.generated.h"

class UBorder;
class UButton;
class UHorizontalBox;
class ULSGameInstance;
class ULSMainMenuWidget;
class ULSSettingsWidget;
class UScrollBox;
class UProgressBar;
class UTextBlock;
class UVerticalBox;
class UWidget;
class UWidgetSwitcher;

/** 菜单动态列表按钮的回调类型 */
UENUM()
enum class ELSMenuProxyAction : uint8
{
	SelectMap,
	SelectHazard
};

/**
 * 动态菜单按钮事件代理 (ULSMenuButtonProxy)
 * 避免为每个动态生成的战区卡片与难度档位手写重复回调，支持任意数量关卡扩展
 */
UCLASS()
class LUMI_SPARK_API ULSMenuButtonProxy : public UObject
{
	GENERATED_BODY()

public:
	void InitProxy(ULSMainMenuWidget* InOwner, ELSMenuProxyAction InAction, int32 InValueIndex);

	UFUNCTION()
	void HandleClicked();

private:
	TWeakObjectPtr<ULSMainMenuWidget> OwnerWidget;
	ELSMenuProxyAction ActionKind = ELSMenuProxyAction::SelectMap;
	int32 ValueIndex = 0;
};

/** 单个战区列表卡片的运行时控件引用 */
USTRUCT()
struct FLSMenuMapCardWidgets
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UBorder> CardBorder = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> AccentStrip = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SelectButton = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText = nullptr;

	bool bUnlocked = false;
	FLinearColor ThemeColor = FLinearColor(0.24f, 0.85f, 0.94f, 1.0f);
};

/**
 * 启动标题页与战区选关页 (ULSMainMenuWidget)
 * 纯 C++ UMG 构建：页 0 为启动标题页（开始行动 / 退出游戏），页 1 为战区选关与出击配置页
 */
UCLASS()
class LUMI_SPARK_API ULSMainMenuWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULSMainMenuWidget(const FObjectInitializer& ObjectInitializer);

	/** 由动态按钮代理统一派发的选关/难度点击处理 */
	void HandleProxyAction(ELSMenuProxyAction ActionKind, int32 ValueIndex);

	/** 切换到指定菜单页（0 = 启动标题页，1 = 战区选关页） */
	UFUNCTION(BlueprintCallable, Category = "Menu|Navigation")
	void SwitchToPage(int32 PageIndex);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	void BuildMenuWidgetTree();
	UWidget* BuildTitlePage();
	UWidget* BuildLevelSelectPage();
	UWidget* BuildLoadingPage();

	UTextBlock* CreateTextBlock(const FText& Text, int32 FontSize, const FLinearColor& Color, bool bAutoWrap = false);
	UButton* CreateActionButton(const FName& ButtonName, const FText& Label, const FLinearColor& BaseColor, int32 FontSize = 16, const FMargin& InPadding = FMargin(26.0f, 12.0f));
	void ApplyButtonColorStyle(UButton* Button, const FLinearColor& BaseColor, const FMargin& InPadding) const;

	void PopulateMapCards();
	void RefreshSelectionDisplay();
	ULSGameInstance* GetLSGameInstance() const;
	ULSSettingsWidget* EnsureSettingsOverlay();

	UFUNCTION()
	void HandleStartButtonClicked();

	UFUNCTION()
	void HandleOpenSettingsClicked();

	UFUNCTION()
	void HandleSettingsClosed();

	UFUNCTION()
	void HandleBackToTitleClicked();

	UFUNCTION()
	void HandleLaunchRaidClicked();

	UFUNCTION()
	void HandleQuitGameClicked();

private:
	UPROPERTY(Transient)
	TObjectPtr<UWidgetSwitcher> PageSwitcher = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> MapListScrollBox = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailRegionCodeText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailTitleText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailDescText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DetailHazardBriefText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UButton> LaunchRaidButton = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LoadingMapTitleText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> LoadingStatusText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> LoadingProgressBar = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<ULSSettingsWidget> SettingsOverlay = nullptr;

	UPROPERTY(Transient)
	TArray<FLSMenuMapCardWidgets> MapCardWidgets;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> HazardButtons;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULSMenuButtonProxy>> ActionProxies;

	UPROPERTY(Transient)
	TArray<TObjectPtr<ULSMenuButtonProxy>> MapCardProxies;
};
