#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "LSFloatingHealthBarWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UImage;
class UProgressBar;
class USizeBox;
class UTextBlock;
class UTexture2D;
class UVerticalBox;

/**
 * 敌人头顶元素附着角标样式配置（支持在蓝图细节面板自定义文案、色彩与图标纹理）
 */
USTRUCT(BlueprintType)
struct LUMI_SPARK_API FLSElementAuraBadgeStyle
{
	GENERATED_BODY()

	// 元素显示短标签（如 "冰" / "火" / "雷" / "水"；留空时自动取 Tag 末尾段名）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElementBadge")
	FText DisplayLabel;

	// 元素主色（用于文字或图标着色）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElementBadge")
	FLinearColor TintColor = FLinearColor::White;

	// 元素角标底板填充色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElementBadge")
	FLinearColor BackgroundColor = FLinearColor(0.05f, 0.07f, 0.10f, 0.88f);

	// 可选自定义图标纹理（配置后优先绘制图标，留空则绘制紧凑彩色文字徽章）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ElementBadge")
	TObjectPtr<UTexture2D> IconTexture = nullptr;
};

/**
 * 敌人头顶浮动血条控件基类 (ULSFloatingHealthBarWidget)
 * 挂载在 Enemy 的 UWidgetComponent 上，支持蓝图 UMG 绑定；
 * 若未绑定蓝图子类控件树，则在 C++ 中自动构建“上方元素附着角标 + 下方经典绿色血条”
 */
UCLASS(Blueprintable)
class LUMI_SPARK_API ULSFloatingHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	ULSFloatingHealthBarWidget(const FObjectInitializer& ObjectInitializer);

	// 刷新血量百分比与数值
	UFUNCTION(BlueprintCallable, Category = "HealthBar")
	void UpdateHealth(float CurrentHealth, float MaxHealth);

	// 刷新当前体表附着的元素标签集合
	UFUNCTION(BlueprintCallable, Category = "HealthBar|Element")
	void UpdateElementAuras(const TArray<FGameplayTag>& ActiveElements);

	// 蓝图表现层事件：供 UMG 蓝图扩展伤害闪烁、渐变动效
	UFUNCTION(BlueprintImplementableEvent, Category = "HealthBar")
	void OnHealthUpdated(float CurrentHealth, float MaxHealth, float HealthPercent);

	// 蓝图表现层事件：当敌人头顶附着元素变更时触发
	UFUNCTION(BlueprintImplementableEvent, Category = "HealthBar|Element")
	void OnElementAurasUpdated(const TArray<FGameplayTag>& ActiveElements);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

	// 根据 CachedActiveElements 重建元素徽章列表
	void RefreshElementAuraWidgets();

	// 解析指定元素 Tag 对应的可配置展示样式
	FLSElementAuraBadgeStyle ResolveBadgeStyle(const FGameplayTag& ElementTag) const;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "HealthBar")
	TObjectPtr<UProgressBar> HealthProgressBar;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "HealthBar")
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(meta = (BindWidgetOptional), BlueprintReadOnly, Category = "HealthBar|Element")
	TObjectPtr<UHorizontalBox> ElementAuraContainer;

	// 是否保持恒定经典绿条（关闭则随血量降低由绿渐变为红）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style")
	bool bKeepConstantGreenColor = true;

	// 自动构建血条时的默认宽度（像素）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style", meta = (ClampMin = "20.0"))
	float HealthBarWidth = 108.0f;

	// 自动构建血条时的默认高度（像素）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style", meta = (ClampMin = "4.0"))
	float HealthBarHeight = 9.0f;

	// 经典敌人头顶绿血条填充色
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style")
	FLinearColor ClassicGreenColor = FLinearColor(0.16f, 0.88f, 0.34f, 1.0f);

	// 血条底槽深色背景
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style")
	FLinearColor TrackBackgroundColor = FLinearColor(0.06f, 0.06f, 0.08f, 0.85f);

	// 血条外框描边颜色
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Style")
	FLinearColor BorderOutlineColor = FLinearColor(0.02f, 0.02f, 0.03f, 0.95f);

	// 各元素附着角标显示配置（可在 Widget 蓝图子类中自由修改文案、配色与图标）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element")
	TMap<FGameplayTag, FLSElementAuraBadgeStyle> ElementBadgeStyles;

	// 元素徽章行与下方血条之间的竖直间距（像素）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element", meta = (ClampMin = "0.0"))
	float ElementBarSpacing = 3.0f;

	// 多个元素并存时的水平间距（像素）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element", meta = (ClampMin = "0.0"))
	float ElementBadgeSpacing = 4.0f;

	// 文字模式徽章的字号
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element", meta = (ClampMin = "8", ClampMax = "32"))
	int32 ElementBadgeFontSize = 11;

	// 图标纹理模式时的绘制尺寸（像素）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element")
	FVector2D ElementIconSize = FVector2D(18.0f, 18.0f);

	// 元素角标内边距
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HealthBar|Element")
	FMargin ElementBadgePadding = FMargin(5.0f, 1.5f);

private:
	// 纯 C++ 回退容器（仅当未提供蓝图控件树时构建）
	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> AutoRootVerticalBox = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<USizeBox> AutoHealthBarSizeBox = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> AutoBorderContainer = nullptr;

	// 缓存最近一次血量与附着元素，确保先更新后建树或重复调用时稳定不闪烁
	float CachedHealthPercent = 1.0f;
	float CachedCurrentHealth = 0.0f;
	float CachedMaxHealth = 0.0f;
	TArray<FGameplayTag> CachedActiveElements;
};
