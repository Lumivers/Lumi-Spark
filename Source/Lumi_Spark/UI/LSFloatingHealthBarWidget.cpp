#include "UI/LSFloatingHealthBarWidget.h"
#include "Core/LSTypes.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "Styling/SlateTypes.h"

ULSFloatingHealthBarWidget::ULSFloatingHealthBarWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 预设常见元素展示样式，允许后续直接在 UMG 子类蓝图里修改文字、色板或替换图标纹理
	auto AddDefaultStyle = [this](const FGameplayTag& Tag, const TCHAR* Label, const FLinearColor& Tint, const FLinearColor& Bg)
	{
		FLSElementAuraBadgeStyle Style;
		Style.DisplayLabel = FText::FromString(Label);
		Style.TintColor = Tint;
		Style.BackgroundColor = Bg;
		ElementBadgeStyles.Add(Tag, MoveTemp(Style));
	};

	AddDefaultStyle(LSTags::TAG_Element_Cryo, TEXT("冰"), FLinearColor(0.45f, 0.93f, 1.0f, 1.0f), FLinearColor(0.05f, 0.14f, 0.22f, 0.90f));
	AddDefaultStyle(LSTags::TAG_Element_Pyro, TEXT("火"), FLinearColor(1.0f, 0.45f, 0.14f, 1.0f), FLinearColor(0.22f, 0.07f, 0.03f, 0.90f));
	AddDefaultStyle(LSTags::TAG_Element_Electro, TEXT("雷"), FLinearColor(0.80f, 0.46f, 1.0f, 1.0f), FLinearColor(0.16f, 0.06f, 0.24f, 0.90f));
	AddDefaultStyle(LSTags::TAG_Element_Hydro, TEXT("水"), FLinearColor(0.24f, 0.70f, 1.0f, 1.0f), FLinearColor(0.04f, 0.12f, 0.24f, 0.90f));
	AddDefaultStyle(LSTags::TAG_Element_Anemo, TEXT("风"), FLinearColor(0.36f, 0.95f, 0.78f, 1.0f), FLinearColor(0.04f, 0.18f, 0.15f, 0.90f));
	AddDefaultStyle(LSTags::TAG_Element_Geo, TEXT("岩"), FLinearColor(1.0f, 0.82f, 0.24f, 1.0f), FLinearColor(0.20f, 0.15f, 0.04f, 0.90f));
}

TSharedRef<SWidget> ULSFloatingHealthBarWidget::RebuildWidget()
{
	// 若挂载的蓝图或纯 C++ 类没有现成 UMG 控件树，则在 C++ 内自动拼装“上方元素角标 + 下方经典绿血条”
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		AutoRootVerticalBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), FName("Auto_FloatingBarRoot"));
		if (AutoRootVerticalBox)
		{
			// 1. 上方元素附着容器（居中排列，无元素时 Collapsed 零占位）
			if (!ElementAuraContainer)
			{
				ElementAuraContainer = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), FName("Auto_ElementAuraContainer"));
			}
			if (ElementAuraContainer)
			{
				ElementAuraContainer->SetVisibility(ESlateVisibility::Collapsed);
				if (UVerticalBoxSlot* AuraSlot = AutoRootVerticalBox->AddChildToVerticalBox(ElementAuraContainer))
				{
					AuraSlot->SetHorizontalAlignment(HAlign_Center);
					AuraSlot->SetVerticalAlignment(VAlign_Bottom);
					AuraSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, ElementBarSpacing));
				}
			}

			// 2. 下方经典绿色血条（锁定固定像素尺寸，确保加了元素徽章后血条不被拉伸变形）
			AutoHealthBarSizeBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), FName("Auto_HealthBarSizeBox"));
			if (AutoHealthBarSizeBox)
			{
				AutoHealthBarSizeBox->SetWidthOverride(HealthBarWidth);
				AutoHealthBarSizeBox->SetHeightOverride(HealthBarHeight);

				AutoBorderContainer = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), FName("Auto_HealthBarBorder"));
				if (AutoBorderContainer)
				{
					AutoBorderContainer->SetPadding(FMargin(1.0f));
					AutoBorderContainer->SetBrush(FSlateColorBrush(FLinearColor::White));
					AutoBorderContainer->SetBrushColor(BorderOutlineColor);

					if (!HealthProgressBar)
					{
						HealthProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), FName("Auto_HealthProgressBar"));
					}

					if (HealthProgressBar)
					{
						// 使用纯白 FillImage 搭配 SetFillColorAndOpacity，避免受引擎默认灰蓝样式偏色影响
						FProgressBarStyle BarStyle = FProgressBarStyle::GetDefault();
						BarStyle.SetBackgroundImage(FSlateColorBrush(TrackBackgroundColor));
						BarStyle.SetFillImage(FSlateColorBrush(FLinearColor::White));
						BarStyle.EnableFillAnimation = false;

						HealthProgressBar->SetWidgetStyle(BarStyle);
						HealthProgressBar->SetPercent(CachedHealthPercent);
						const FLinearColor InitColor = bKeepConstantGreenColor
							? ClassicGreenColor
							: FLinearColor::LerpUsingHSV(FLinearColor(1.0f, 0.2f, 0.2f), ClassicGreenColor, CachedHealthPercent);
						HealthProgressBar->SetFillColorAndOpacity(InitColor);

						AutoBorderContainer->SetContent(HealthProgressBar);
					}

					AutoHealthBarSizeBox->SetContent(AutoBorderContainer);
				}

				if (UVerticalBoxSlot* BarSlot = AutoRootVerticalBox->AddChildToVerticalBox(AutoHealthBarSizeBox))
				{
					BarSlot->SetHorizontalAlignment(HAlign_Center);
					BarSlot->SetVerticalAlignment(VAlign_Bottom);
				}
			}

			WidgetTree->RootWidget = AutoRootVerticalBox;
		}
	}

	RefreshElementAuraWidgets();
	return Super::RebuildWidget();
}

void ULSFloatingHealthBarWidget::UpdateHealth(float CurrentHealth, float MaxHealth)
{
	const float Percent = MaxHealth > 0.0f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
	CachedHealthPercent = Percent;
	CachedCurrentHealth = CurrentHealth;
	CachedMaxHealth = MaxHealth;

	if (HealthProgressBar)
	{
		HealthProgressBar->SetPercent(Percent);
		// 默认保持经典绿色；若关闭常绿选项，则随血量降低由绿过渡至红
		const FLinearColor BarColor = bKeepConstantGreenColor
			? ClassicGreenColor
			: FLinearColor::LerpUsingHSV(FLinearColor(1.0f, 0.2f, 0.2f), ClassicGreenColor, Percent);
		HealthProgressBar->SetFillColorAndOpacity(BarColor);
	}

	if (HealthText)
	{
		HealthText->SetText(FText::FromString(FString::Printf(TEXT("%.0f / %.0f"), CurrentHealth, MaxHealth)));
	}

	OnHealthUpdated(CurrentHealth, MaxHealth, Percent);
}

void ULSFloatingHealthBarWidget::UpdateElementAuras(const TArray<FGameplayTag>& ActiveElements)
{
	if (CachedActiveElements == ActiveElements)
	{
		return;
	}

	CachedActiveElements = ActiveElements;
	RefreshElementAuraWidgets();
	OnElementAurasUpdated(CachedActiveElements);
}

void ULSFloatingHealthBarWidget::RefreshElementAuraWidgets()
{
	if (!ElementAuraContainer || !WidgetTree)
	{
		return;
	}

	ElementAuraContainer->ClearChildren();

	if (CachedActiveElements.IsEmpty())
	{
		ElementAuraContainer->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ElementAuraContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

	for (int32 Index = 0; Index < CachedActiveElements.Num(); ++Index)
	{
		const FGameplayTag& ElemTag = CachedActiveElements[Index];
		if (!ElemTag.IsValid())
		{
			continue;
		}

		const FLSElementAuraBadgeStyle Style = ResolveBadgeStyle(ElemTag);
		UBorder* BadgeBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		if (!BadgeBorder)
		{
			continue;
		}

		BadgeBorder->SetPadding(ElementBadgePadding);
		BadgeBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
		BadgeBorder->SetBrushColor(Style.BackgroundColor);
		BadgeBorder->SetHorizontalAlignment(HAlign_Center);
		BadgeBorder->SetVerticalAlignment(VAlign_Center);

		if (Style.IconTexture)
		{
			if (UImage* IconImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass()))
			{
				IconImage->SetBrushFromTexture(Style.IconTexture, false);
				IconImage->SetDesiredSizeOverride(ElementIconSize);
				IconImage->SetColorAndOpacity(Style.TintColor);
				BadgeBorder->SetContent(IconImage);
			}
		}
		else if (UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass()))
		{
			LabelText->SetText(Style.DisplayLabel);
			LabelText->SetColorAndOpacity(FSlateColor(Style.TintColor));
			LabelText->SetJustification(ETextJustify::Center);
			LabelText->SetShadowOffset(FVector2D(1.0f, 1.0f));
			LabelText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.95f));
			FSlateFontInfo FontInfo = LabelText->GetFont();
			FontInfo.Size = ElementBadgeFontSize;
			LabelText->SetFont(FontInfo);
			BadgeBorder->SetContent(LabelText);
		}

		if (UHorizontalBoxSlot* BadgeSlot = ElementAuraContainer->AddChildToHorizontalBox(BadgeBorder))
		{
			const float RightPad = (Index + 1 < CachedActiveElements.Num()) ? ElementBadgeSpacing : 0.0f;
			BadgeSlot->SetPadding(FMargin(0.0f, 0.0f, RightPad, 0.0f));
			BadgeSlot->SetHorizontalAlignment(HAlign_Center);
			BadgeSlot->SetVerticalAlignment(VAlign_Center);
		}
	}
}

FLSElementAuraBadgeStyle ULSFloatingHealthBarWidget::ResolveBadgeStyle(const FGameplayTag& ElementTag) const
{
	if (const FLSElementAuraBadgeStyle* Found = ElementBadgeStyles.Find(ElementTag))
	{
		if (!Found->DisplayLabel.IsEmpty() || Found->IconTexture)
		{
			return *Found;
		}
	}

	// 未命中配置表时自动截取 Tag 末尾短名作兜底显示，避免硬编码漏掉新增元素
	FLSElementAuraBadgeStyle FallbackStyle;
	FString TagNameStr = ElementTag.ToString();
	FString ShortName = TagNameStr;
	TagNameStr.Split(TEXT("."), nullptr, &ShortName, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	FallbackStyle.DisplayLabel = FText::FromString(ShortName);
	return FallbackStyle;
}
