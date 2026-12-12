#include "UI/LSSettingsWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/ScrollBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/LSGameUserSettings.h"
#include "InputCoreTypes.h"
#include "Styling/SlateTypes.h"

namespace LSSettingsColors
{
	static const FLinearColor Backdrop(0.015f, 0.022f, 0.040f, 0.88f);
	static const FLinearColor CardMain(0.055f, 0.072f, 0.115f, 0.97f);
	static const FLinearColor CardSection(0.038f, 0.048f, 0.078f, 0.94f);
	static const FLinearColor AccentCyan(0.18f, 0.72f, 0.86f, 1.0f);
	static const FLinearColor ActionTeal(0.14f, 0.62f, 0.50f, 1.0f);
	static const FLinearColor ActionBlue(0.16f, 0.42f, 0.68f, 1.0f);
	static const FLinearColor ActionGray(0.20f, 0.22f, 0.27f, 1.0f);
	static const FLinearColor TextPrimary(0.95f, 0.97f, 1.0f, 1.0f);
	static const FLinearColor TextSecondary(0.74f, 0.81f, 0.90f, 0.92f);
	static const FLinearColor TextMuted(0.54f, 0.60f, 0.68f, 0.88f);
	static const FLinearColor StatusOk(0.32f, 0.90f, 0.62f, 1.0f);
	static const FLinearColor StatusWarn(0.96f, 0.78f, 0.28f, 1.0f);
}

void ULSSettingsButtonProxy::InitProxy(ULSSettingsWidget* InOwner, ELSSettingsProxyAction InAction, int32 InValue)
{
	OwnerWidget = InOwner;
	ActionKind = InAction;
	Value = InValue;
}

void ULSSettingsButtonProxy::HandleClicked()
{
	if (ULSSettingsWidget* Owner = OwnerWidget.Get())
	{
		Owner->HandleOptionAction(ActionKind, Value);
	}
}

ULSSettingsWidget::ULSSettingsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> ULSSettingsWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildSettingsWidgetTree();
	}
	return Super::RebuildWidget();
}

void ULSSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildSettingsWidgetTree();
	}
}

void ULSSettingsWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshFromSettings();
}

FReply ULSSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!InKeyEvent.IsRepeat() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		CloseSettingsPanel();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

UTextBlock* ULSSettingsWidget::CreateTextBlock(const FText& Text, int32 FontSize, const FLinearColor& Color, bool bAutoWrap)
{
	UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	Block->SetText(Text);
	Block->SetColorAndOpacity(FSlateColor(Color));
	Block->SetAutoWrapText(bAutoWrap);
	Block->SetShadowOffset(FVector2D(1.0f, 1.0f));
	Block->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.75f));

	FSlateFontInfo FontInfo = Block->GetFont();
	FontInfo.Size = FontSize;
	Block->SetFont(FontInfo);
	return Block;
}

static void TintSettingsColorPreserveAlpha(const FLinearColor& Base, float Scale, FLinearColor& OutColor)
{
	OutColor = FLinearColor(
		FMath::Clamp(Base.R * Scale, 0.0f, 1.0f),
		FMath::Clamp(Base.G * Scale, 0.0f, 1.0f),
		FMath::Clamp(Base.B * Scale, 0.0f, 1.0f),
		Base.A);
}

void ULSSettingsWidget::ApplyButtonColorStyle(UButton* Button, const FLinearColor& BaseColor, const FMargin& InPadding) const
{
	if (!Button)
	{
		return;
	}

	FLinearColor HoverColor;
	FLinearColor PressColor;
	TintSettingsColorPreserveAlpha(BaseColor, 1.25f, HoverColor);
	TintSettingsColorPreserveAlpha(BaseColor, 0.78f, PressColor);

	FButtonStyle Style;
	Style.SetNormal(FSlateColorBrush(BaseColor));
	Style.SetHovered(FSlateColorBrush(HoverColor));
	Style.SetPressed(FSlateColorBrush(PressColor));
	Style.SetDisabled(FSlateColorBrush(FLinearColor(0.10f, 0.12f, 0.15f, 0.75f)));
	Style.SetNormalPadding(InPadding);
	Style.SetPressedPadding(FMargin(InPadding.Left, InPadding.Top + 1.0f, InPadding.Right, FMath::Max(0.0f, InPadding.Bottom - 1.0f)));
	Button->SetStyle(Style);
}

UButton* ULSSettingsWidget::CreateActionButton(const FName& ButtonName, const FText& Label, const FLinearColor& BaseColor, int32 FontSize, const FMargin& InPadding)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
	ApplyButtonColorStyle(Btn, BaseColor, InPadding);

	UTextBlock* LabelBlock = CreateTextBlock(Label, FontSize, LSSettingsColors::TextPrimary);
	LabelBlock->SetJustification(ETextJustify::Center);
	Btn->SetContent(LabelBlock);
	return Btn;
}

void ULSSettingsWidget::StyleSlider(USlider* Slider) const
{
	if (!Slider)
	{
		return;
	}

	FSlateColorBrush BarNormal(FLinearColor(0.16f, 0.21f, 0.30f, 1.0f));
	FSlateColorBrush BarHovered(FLinearColor(0.22f, 0.32f, 0.44f, 1.0f));
	FSlateColorBrush ThumbNormal(LSSettingsColors::AccentCyan);
	ThumbNormal.ImageSize = FVector2D(14.0f, 20.0f);
	FSlateColorBrush ThumbHovered(FLinearColor(0.45f, 0.90f, 1.0f, 1.0f));
	ThumbHovered.ImageSize = FVector2D(16.0f, 22.0f);

	FSliderStyle SliderStyle;
	SliderStyle.SetNormalBarImage(BarNormal);
	SliderStyle.SetHoveredBarImage(BarHovered);
	SliderStyle.SetDisabledBarImage(BarNormal);
	SliderStyle.SetNormalThumbImage(ThumbNormal);
	SliderStyle.SetHoveredThumbImage(ThumbHovered);
	SliderStyle.SetDisabledThumbImage(ThumbNormal);
	SliderStyle.SetBarThickness(5.0f);

	Slider->SetWidgetStyle(SliderStyle);
	Slider->SetSliderBarColor(FLinearColor::White);
	Slider->SetSliderHandleColor(FLinearColor::White);
}

void ULSSettingsWidget::BuildSettingsWidgetTree()
{
	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsRootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsBackdrop"));
	Backdrop->SetBrush(FSlateColorBrush(FLinearColor::White));
	Backdrop->SetBrushColor(LSSettingsColors::Backdrop);
	if (UCanvasPanelSlot* BgSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		BgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BgSlot->SetOffsets(FMargin(0.0f));
	}

	USizeBox* CardFrameSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	CardFrameSize->SetWidthOverride(920.0f);
	CardFrameSize->SetMaxDesiredHeight(700.0f);

	UBorder* MainCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("SettingsMainCard"));
	MainCard->SetBrush(FSlateColorBrush(FLinearColor::White));
	MainCard->SetBrushColor(LSSettingsColors::CardMain);
	MainCard->SetPadding(FMargin(0.0f));

	UVerticalBox* CardRootVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// 顶部强调细线
	USizeBox* AccentSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	AccentSize->SetHeightOverride(4.0f);
	UBorder* AccentBar = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	AccentBar->SetBrush(FSlateColorBrush(FLinearColor::White));
	AccentBar->SetBrushColor(LSSettingsColors::AccentCyan);
	AccentSize->SetContent(AccentBar);
	CardRootVBox->AddChildToVerticalBox(AccentSize);

	// 内边距容器
	UBorder* ContentPad = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	ContentPad->SetBrush(FSlateColorBrush(FLinearColor(0.0f, 0.0f, 0.0f, 0.0f)));
	ContentPad->SetPadding(FMargin(32.0f, 24.0f, 32.0f, 24.0f));

	UVerticalBox* MainVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// ─── 页眉 ───
	UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* TitleBlock = CreateTextBlock(FText::FromString(TEXT("系统设置 · SETTINGS")), 22, LSSettingsColors::TextPrimary);
	HeaderRow->AddChildToHorizontalBox(TitleBlock);

	USpacer* HeaderSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(HeaderSpacer))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	UTextBlock* EscHint = CreateTextBlock(FText::FromString(TEXT("[Esc] 关闭")), 12, LSSettingsColors::TextMuted);
	if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(EscHint))
	{
		S->SetVerticalAlignment(VAlign_Center);
	}

	if (UVerticalBoxSlot* S = MainVBox->AddChildToVerticalBox(HeaderRow))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 16.0f));
	}

	// ─── 滚动主内容区 ───
	USizeBox* ScrollContainer = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ScrollContainer->SetHeightOverride(500.0f);
	UScrollBox* SettingsScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("SettingsScrollBox"));
	UVerticalBox* ScrollVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// 1. 显示设置
	UVerticalBox* DisplayBox = nullptr;
	CreateSectionCard(ScrollVBox, FText::FromString(TEXT("显示设置 · DISPLAY")), DisplayBox);
	if (DisplayBox)
	{
		TArray<TPair<FText, int32>> WindowOptions = {
			{ FText::FromString(TEXT("无边框全屏")), static_cast<int32>(EWindowMode::WindowedFullscreen) },
			{ FText::FromString(TEXT("独占全屏")), static_cast<int32>(EWindowMode::Fullscreen) },
			{ FText::FromString(TEXT("窗口化")), static_cast<int32>(EWindowMode::Windowed) }
		};
		AddSegmentedRow(DisplayBox, FText::FromString(TEXT("显示模式")), ELSSettingsProxyAction::WindowMode, WindowOptions, WindowModeButtons);

		AddResolutionStepperRow(DisplayBox);

		TArray<TPair<FText, int32>> VSyncOptions = {
			{ FText::FromString(TEXT("关闭")), 0 },
			{ FText::FromString(TEXT("开启")), 1 }
		};
		AddSegmentedRow(DisplayBox, FText::FromString(TEXT("垂直同步")), ELSSettingsProxyAction::VSync, VSyncOptions, VSyncButtons);

		TArray<TPair<FText, int32>> FPSOptions = {
			{ FText::FromString(TEXT("不限制")), 0 },
			{ FText::FromString(TEXT("60")), 60 },
			{ FText::FromString(TEXT("120")), 120 },
			{ FText::FromString(TEXT("144")), 144 },
			{ FText::FromString(TEXT("240")), 240 }
		};
		AddSegmentedRow(DisplayBox, FText::FromString(TEXT("帧率上限")), ELSSettingsProxyAction::FrameRateLimit, FPSOptions, FrameRateButtons);
	}

	// 2. 画质与清晰度
	UVerticalBox* GraphicsBox = nullptr;
	CreateSectionCard(ScrollVBox, FText::FromString(TEXT("画质与清晰度 · GRAPHICS")), GraphicsBox);
	if (GraphicsBox)
	{
		TArray<TPair<FText, int32>> QualityOptions = {
			{ FText::FromString(TEXT("低")), 0 },
			{ FText::FromString(TEXT("中")), 1 },
			{ FText::FromString(TEXT("高")), 2 },
			{ FText::FromString(TEXT("极高")), 3 }
		};
		AddSegmentedRow(GraphicsBox, FText::FromString(TEXT("综合画质")), ELSSettingsProxyAction::QualityPreset, QualityOptions, QualityPresetButtons);

		QualityCustomNoteText = CreateTextBlock(
			FText::FromString(TEXT("注：当前渲染比例独立控制，100% 即原生点对点输出")),
			11,
			LSSettingsColors::TextMuted);
		if (UVerticalBoxSlot* S = GraphicsBox->AddChildToVerticalBox(QualityCustomNoteText))
		{
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		AddSliderRow(
			GraphicsBox,
			FText::FromString(TEXT("渲染比例")),
			50.0f,
			125.0f,
			5.0f,
			ScreenPercentageSlider,
			ScreenPercentageValueText,
			FText::FromString(TEXT("建议 85%~100%，低于 100% 可提升高分辨率帧率")));
		if (ScreenPercentageSlider)
		{
			ScreenPercentageSlider->OnValueChanged.AddDynamic(this, &ULSSettingsWidget::HandleScreenPercentageChanged);
		}

		TArray<TPair<FText, int32>> AAOptions = {
			{ FText::FromString(TEXT("关闭")), 0 },
			{ FText::FromString(TEXT("FXAA")), 1 },
			{ FText::FromString(TEXT("TAA")), 2 },
			{ FText::FromString(TEXT("TSR (推荐)")), 4 }
		};
		AddSegmentedRow(
			GraphicsBox,
			FText::FromString(TEXT("抗锯齿模式")),
			ELSSettingsProxyAction::AntiAliasing,
			AAOptions,
			AntiAliasingButtons,
			FText::FromString(TEXT("开启 Lumen 时推荐 TSR，兼顾边缘抗锯齿与屏占比缩放；TAA/FXAA 更偏原生锐利")));

		TArray<TPair<FText, int32>> MotionBlurOptions = {
			{ FText::FromString(TEXT("关闭")), 0 },
			{ FText::FromString(TEXT("开启")), 1 }
		};
		AddSegmentedRow(GraphicsBox, FText::FromString(TEXT("动态模糊")), ELSSettingsProxyAction::MotionBlur, MotionBlurOptions, MotionBlurButtons);
	}

	// 3. 操作与音频
	UVerticalBox* ControlAudioBox = nullptr;
	CreateSectionCard(ScrollVBox, FText::FromString(TEXT("操作与音频 · CONTROLS & AUDIO")), ControlAudioBox);
	if (ControlAudioBox)
	{
		AddSliderRow(
			ControlAudioBox,
			FText::FromString(TEXT("视角灵敏度")),
			0.2f,
			3.0f,
			0.05f,
			MouseSensitivitySlider,
			MouseSensitivityValueText);
		if (MouseSensitivitySlider)
		{
			MouseSensitivitySlider->OnValueChanged.AddDynamic(this, &ULSSettingsWidget::HandleMouseSensitivityChanged);
		}

		AddSliderRow(
			ControlAudioBox,
			FText::FromString(TEXT("开镜灵敏度倍率")),
			0.2f,
			1.5f,
			0.05f,
			ADSSensitivitySlider,
			ADSSensitivityValueText);
		if (ADSSensitivitySlider)
		{
			ADSSensitivitySlider->OnValueChanged.AddDynamic(this, &ULSSettingsWidget::HandleADSSensitivityChanged);
		}

		AddSliderRow(
			ControlAudioBox,
			FText::FromString(TEXT("主音量")),
			0.0f,
			1.0f,
			0.05f,
			MasterVolumeSlider,
			MasterVolumeValueText);
		if (MasterVolumeSlider)
		{
			MasterVolumeSlider->OnValueChanged.AddDynamic(this, &ULSSettingsWidget::HandleMasterVolumeChanged);
		}
	}

	SettingsScroll->AddChild(ScrollVBox);
	ScrollContainer->SetContent(SettingsScroll);
	if (UVerticalBoxSlot* S = MainVBox->AddChildToVerticalBox(ScrollContainer))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	}

	// ─── 底部按钮栏 ───
	UHorizontalBox* FooterRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UButton* ResetBtn = CreateActionButton(FName("Btn_SettingsReset"), FText::FromString(TEXT("恢复默认")), LSSettingsColors::ActionGray, 14, FMargin(20.0f, 10.0f));
	ResetBtn->OnClicked.AddDynamic(this, &ULSSettingsWidget::HandleResetDefaultsClicked);
	FooterRow->AddChildToHorizontalBox(ResetBtn);

	FooterStatusText = CreateTextBlock(FText::GetEmpty(), 12, LSSettingsColors::TextMuted);
	if (UHorizontalBoxSlot* S = FooterRow->AddChildToHorizontalBox(FooterStatusText))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(16.0f, 0.0f));
	}

	UButton* CloseBtn = CreateActionButton(FName("Btn_SettingsClose"), FText::FromString(TEXT("返回")), LSSettingsColors::ActionGray, 14, FMargin(22.0f, 10.0f));
	CloseBtn->OnClicked.AddDynamic(this, &ULSSettingsWidget::HandleCloseClicked);
	if (UHorizontalBoxSlot* S = FooterRow->AddChildToHorizontalBox(CloseBtn))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
	}

	UButton* ApplyBtn = CreateActionButton(FName("Btn_SettingsApply"), FText::FromString(TEXT("应用并保存")), LSSettingsColors::ActionTeal, 15, FMargin(26.0f, 10.0f));
	ApplyBtn->OnClicked.AddDynamic(this, &ULSSettingsWidget::HandleApplyClicked);
	FooterRow->AddChildToHorizontalBox(ApplyBtn);

	MainVBox->AddChildToVerticalBox(FooterRow);
	ContentPad->SetContent(MainVBox);
	CardRootVBox->AddChildToVerticalBox(ContentPad);
	MainCard->SetContent(CardRootVBox);
	CardFrameSize->SetContent(MainCard);

	if (UCanvasPanelSlot* CardSlot = RootCanvas->AddChildToCanvas(CardFrameSize))
	{
		CardSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CardSlot->SetAutoSize(true);
	}
}

void ULSSettingsWidget::AddSectionTitle(UVerticalBox* ParentBox, const FText& TitleText)
{
	UTextBlock* TitleBlock = CreateTextBlock(TitleText, 13, LSSettingsColors::AccentCyan);
	if (UVerticalBoxSlot* S = ParentBox->AddChildToVerticalBox(TitleBlock))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}
}

UBorder* ULSSettingsWidget::CreateSectionCard(UVerticalBox* ParentBox, const FText& SectionTitle, UVerticalBox*& OutContentBox)
{
	UBorder* Card = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Card->SetBrush(FSlateColorBrush(FLinearColor::White));
	Card->SetBrushColor(LSSettingsColors::CardSection);
	Card->SetPadding(FMargin(20.0f, 16.0f));

	OutContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	AddSectionTitle(OutContentBox, SectionTitle);
	Card->SetContent(OutContentBox);

	if (UVerticalBoxSlot* S = ParentBox->AddChildToVerticalBox(Card))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	return Card;
}

void ULSSettingsWidget::AddSegmentedRow(
	UVerticalBox* ParentBox,
	const FText& LabelText,
	ELSSettingsProxyAction ActionKind,
	const TArray<TPair<FText, int32>>& Options,
	TArray<TPair<TObjectPtr<UButton>, int32>>& OutButtons,
	const FText& HintText)
{
	UVerticalBox* RowWrap = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(200.0f);
	UTextBlock* LabelBlock = CreateTextBlock(LabelText, 14, LSSettingsColors::TextPrimary);
	LabelBox->SetContent(LabelBlock);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelBox))
	{
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	OutButtons.Reset();
	for (int32 i = 0; i < Options.Num(); ++i)
	{
		const FName BtnName(*FString::Printf(TEXT("Btn_Seg_%d_%d"), static_cast<int32>(ActionKind), i));
		UButton* OptBtn = CreateActionButton(BtnName, Options[i].Key, LSSettingsColors::ActionGray, 13, FMargin(12.0f, 7.0f));

		ULSSettingsButtonProxy* Proxy = NewObject<ULSSettingsButtonProxy>(this);
		Proxy->InitProxy(this, ActionKind, Options[i].Value);
		ActionProxies.Add(Proxy);
		OptBtn->OnClicked.AddDynamic(Proxy, &ULSSettingsButtonProxy::HandleClicked);

		OutButtons.Add(TPair<TObjectPtr<UButton>, int32>(OptBtn, Options[i].Value));
		if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(OptBtn))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(0.0f, 0.0f, (i + 1 < Options.Num()) ? 8.0f : 0.0f, 0.0f));
		}
	}

	RowWrap->AddChildToVerticalBox(Row);

	if (!HintText.IsEmpty())
	{
		UTextBlock* HintBlock = CreateTextBlock(HintText, 11, LSSettingsColors::TextMuted, true);
		if (UVerticalBoxSlot* S = RowWrap->AddChildToVerticalBox(HintBlock))
		{
			S->SetPadding(FMargin(216.0f, 4.0f, 0.0f, 0.0f));
		}
	}

	if (UVerticalBoxSlot* S = ParentBox->AddChildToVerticalBox(RowWrap))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}
}

void ULSSettingsWidget::AddResolutionStepperRow(UVerticalBox* ParentBox)
{
	UVerticalBox* RowWrap = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(200.0f);
	UTextBlock* LabelBlock = CreateTextBlock(FText::FromString(TEXT("分辨率")), 14, LSSettingsColors::TextPrimary);
	LabelBox->SetContent(LabelBlock);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelBox))
	{
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	UButton* PrevBtn = CreateActionButton(FName("Btn_ResPrev"), FText::FromString(TEXT("◀")), LSSettingsColors::ActionGray, 13, FMargin(16.0f, 7.0f));
	ULSSettingsButtonProxy* PrevProxy = NewObject<ULSSettingsButtonProxy>(this);
	PrevProxy->InitProxy(this, ELSSettingsProxyAction::ResolutionStep, -1);
	ActionProxies.Add(PrevProxy);
	PrevBtn->OnClicked.AddDynamic(PrevProxy, &ULSSettingsButtonProxy::HandleClicked);
	Row->AddChildToHorizontalBox(PrevBtn);

	UBorder* ValueBox = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	ValueBox->SetBrush(FSlateColorBrush(FLinearColor::White));
	ValueBox->SetBrushColor(FLinearColor(0.08f, 0.11f, 0.17f, 1.0f));
	ValueBox->SetPadding(FMargin(16.0f, 7.0f));
	ResolutionValueText = CreateTextBlock(FText::FromString(TEXT("3840 × 2160")), 14, LSSettingsColors::TextPrimary);
	ResolutionValueText->SetJustification(ETextJustify::Center);
	ValueBox->SetContent(ResolutionValueText);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(ValueBox))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetPadding(FMargin(8.0f, 0.0f));
	}

	UButton* NextBtn = CreateActionButton(FName("Btn_ResNext"), FText::FromString(TEXT("▶")), LSSettingsColors::ActionGray, 13, FMargin(16.0f, 7.0f));
	ULSSettingsButtonProxy* NextProxy = NewObject<ULSSettingsButtonProxy>(this);
	NextProxy->InitProxy(this, ELSSettingsProxyAction::ResolutionStep, 1);
	ActionProxies.Add(NextProxy);
	NextBtn->OnClicked.AddDynamic(NextProxy, &ULSSettingsButtonProxy::HandleClicked);
	Row->AddChildToHorizontalBox(NextBtn);

	RowWrap->AddChildToVerticalBox(Row);

	if (GIsEditor)
	{
		UTextBlock* PieNote = CreateTextBlock(
			FText::FromString(TEXT("注：编辑器 PIE 中不调整主窗口尺寸，独立运行或打包版中将按所选分辨率生效")),
			11,
			LSSettingsColors::TextMuted,
			true);
		if (UVerticalBoxSlot* S = RowWrap->AddChildToVerticalBox(PieNote))
		{
			S->SetPadding(FMargin(216.0f, 4.0f, 0.0f, 0.0f));
		}
	}

	if (UVerticalBoxSlot* S = ParentBox->AddChildToVerticalBox(RowWrap))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}
}

void ULSSettingsWidget::AddSliderRow(
	UVerticalBox* ParentBox,
	const FText& LabelText,
	float MinVal,
	float MaxVal,
	float StepSize,
	TObjectPtr<USlider>& OutSlider,
	TObjectPtr<UTextBlock>& OutValueText,
	const FText& HintText)
{
	UVerticalBox* RowWrap = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	USizeBox* LabelBox = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LabelBox->SetWidthOverride(200.0f);
	UTextBlock* LabelBlock = CreateTextBlock(LabelText, 14, LSSettingsColors::TextPrimary);
	LabelBox->SetContent(LabelBlock);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(LabelBox))
	{
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	OutSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass());
	OutSlider->SetMinValue(MinVal);
	OutSlider->SetMaxValue(MaxVal);
	OutSlider->SetStepSize(StepSize);
	OutSlider->MouseUsesStep = true;
	StyleSlider(OutSlider);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(OutSlider))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		S->SetVerticalAlignment(VAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 16.0f, 0.0f));
	}

	USizeBox* ValueSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ValueSize->SetWidthOverride(82.0f);
	OutValueText = CreateTextBlock(FText::FromString(TEXT("100%")), 14, LSSettingsColors::AccentCyan);
	OutValueText->SetJustification(ETextJustify::Right);
	ValueSize->SetContent(OutValueText);
	if (UHorizontalBoxSlot* S = Row->AddChildToHorizontalBox(ValueSize))
	{
		S->SetVerticalAlignment(VAlign_Center);
	}

	RowWrap->AddChildToVerticalBox(Row);

	if (!HintText.IsEmpty())
	{
		UTextBlock* HintBlock = CreateTextBlock(HintText, 11, LSSettingsColors::TextMuted, true);
		if (UVerticalBoxSlot* S = RowWrap->AddChildToVerticalBox(HintBlock))
		{
			S->SetPadding(FMargin(216.0f, 3.0f, 0.0f, 0.0f));
		}
	}

	if (UVerticalBoxSlot* S = ParentBox->AddChildToVerticalBox(RowWrap))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}
}

void ULSSettingsWidget::RefreshFromSettings()
{
	bIsRefreshingUI = true;

	AvailableResolutions = ULSGameUserSettings::GetAvailableScreenResolutions();
	if (AvailableResolutions.IsEmpty())
	{
		AvailableResolutions.Add(FIntPoint(1920, 1080));
	}

	FIntPoint CurrentRes(1920, 1080);
	if (const ULSGameUserSettings* Settings = ULSGameUserSettings::GetLSGameUserSettings())
	{
		PendingWindowMode = Settings->GetFullscreenMode();
		CurrentRes = Settings->GetScreenResolution();
		bPendingVSync = Settings->IsVSyncEnabled();
		PendingFrameRateLimit = FMath::RoundToInt(Settings->GetFrameRateLimit());
		PendingQualityPreset = Settings->GetGraphicsQualityPreset();
		PendingScreenPercentage = Settings->GetScreenPercentageValue();
		PendingAntiAliasing = Settings->GetAntiAliasingMethod();
		bPendingMotionBlur = Settings->IsMotionBlurEnabled();
		PendingMouseSensitivity = Settings->GetMouseSensitivity();
		PendingADSSensitivity = Settings->GetADSSensitivityMultiplier();
		PendingMasterVolume = Settings->GetMasterVolume();
	}

	PendingResolutionIndex = AvailableResolutions.IndexOfByKey(CurrentRes);
	if (PendingResolutionIndex == INDEX_NONE)
	{
		AvailableResolutions.Add(CurrentRes);
		PendingResolutionIndex = AvailableResolutions.Num() - 1;
	}

	RefreshVisualState();
	SetStatusMessage(FText::FromString(TEXT("修改后请点击「应用并保存」")), LSSettingsColors::TextMuted);
	bIsRefreshingUI = false;
}

void ULSSettingsWidget::RefreshVisualState()
{
	bIsRefreshingUI = true;

	UpdateSegmentedGroupHighlight(WindowModeButtons, static_cast<int32>(PendingWindowMode));
	UpdateSegmentedGroupHighlight(VSyncButtons, bPendingVSync ? 1 : 0);
	UpdateSegmentedGroupHighlight(FrameRateButtons, PendingFrameRateLimit);
	UpdateSegmentedGroupHighlight(QualityPresetButtons, PendingQualityPreset);
	UpdateSegmentedGroupHighlight(AntiAliasingButtons, PendingAntiAliasing);
	UpdateSegmentedGroupHighlight(MotionBlurButtons, bPendingMotionBlur ? 1 : 0);

	if (ResolutionValueText && AvailableResolutions.IsValidIndex(PendingResolutionIndex))
	{
		const FIntPoint& Res = AvailableResolutions[PendingResolutionIndex];
		ResolutionValueText->SetText(FText::FromString(FString::Printf(TEXT("%d × %d"), Res.X, Res.Y)));
	}

	if (ScreenPercentageSlider)
	{
		ScreenPercentageSlider->SetValue(PendingScreenPercentage);
	}
	if (ScreenPercentageValueText)
	{
		ScreenPercentageValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), PendingScreenPercentage)));
	}

	if (MouseSensitivitySlider)
	{
		MouseSensitivitySlider->SetValue(PendingMouseSensitivity);
	}
	if (MouseSensitivityValueText)
	{
		MouseSensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2fx"), PendingMouseSensitivity)));
	}

	if (ADSSensitivitySlider)
	{
		ADSSensitivitySlider->SetValue(PendingADSSensitivity);
	}
	if (ADSSensitivityValueText)
	{
		ADSSensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2fx"), PendingADSSensitivity)));
	}

	if (MasterVolumeSlider)
	{
		MasterVolumeSlider->SetValue(PendingMasterVolume);
	}
	if (MasterVolumeValueText)
	{
		MasterVolumeValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), PendingMasterVolume * 100.0f)));
	}

	bIsRefreshingUI = false;
}

void ULSSettingsWidget::UpdateSegmentedGroupHighlight(const TArray<TPair<TObjectPtr<UButton>, int32>>& GroupButtons, int32 ActiveValue) const
{
	for (const TPair<TObjectPtr<UButton>, int32>& Pair : GroupButtons)
	{
		if (UButton* Btn = Pair.Key.Get())
		{
			const bool bIsSelected = (Pair.Value == ActiveValue);
			ApplyButtonColorStyle(Btn, bIsSelected ? LSSettingsColors::ActionBlue : LSSettingsColors::ActionGray, FMargin(12.0f, 7.0f));
		}
	}
}

void ULSSettingsWidget::SetStatusMessage(const FText& Message, const FLinearColor& Color)
{
	if (FooterStatusText)
	{
		FooterStatusText->SetText(Message);
		FooterStatusText->SetColorAndOpacity(FSlateColor(Color));
	}
}

void ULSSettingsWidget::MarkPendingDirty()
{
	if (!bIsRefreshingUI)
	{
		SetStatusMessage(FText::FromString(TEXT("存在未保存的更改，点击「应用并保存」生效")), LSSettingsColors::StatusWarn);
	}
}

void ULSSettingsWidget::HandleOptionAction(ELSSettingsProxyAction ActionKind, int32 Value)
{
	switch (ActionKind)
	{
	case ELSSettingsProxyAction::WindowMode:
		PendingWindowMode = static_cast<EWindowMode::Type>(Value);
		break;
	case ELSSettingsProxyAction::ResolutionStep:
		if (!AvailableResolutions.IsEmpty())
		{
			const int32 Count = AvailableResolutions.Num();
			PendingResolutionIndex = (PendingResolutionIndex + Value + Count) % Count;
		}
		break;
	case ELSSettingsProxyAction::VSync:
		bPendingVSync = (Value != 0);
		break;
	case ELSSettingsProxyAction::FrameRateLimit:
		PendingFrameRateLimit = Value;
		break;
	case ELSSettingsProxyAction::QualityPreset:
		PendingQualityPreset = FMath::Clamp(Value, 0, 3);
		break;
	case ELSSettingsProxyAction::AntiAliasing:
		PendingAntiAliasing = Value;
		break;
	case ELSSettingsProxyAction::MotionBlur:
		bPendingMotionBlur = (Value != 0);
		break;
	}

	RefreshVisualState();
	MarkPendingDirty();
}

void ULSSettingsWidget::HandleScreenPercentageChanged(float NewValue)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	const float Snapped = FMath::Clamp(FMath::RoundToFloat(NewValue / 5.0f) * 5.0f, 50.0f, 125.0f);
	PendingScreenPercentage = Snapped;
	if (ScreenPercentageValueText)
	{
		ScreenPercentageValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), Snapped)));
	}
	MarkPendingDirty();
}

void ULSSettingsWidget::HandleMouseSensitivityChanged(float NewValue)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	PendingMouseSensitivity = FMath::Clamp(FMath::RoundToFloat(NewValue * 20.0f) / 20.0f, 0.2f, 3.0f);
	if (MouseSensitivityValueText)
	{
		MouseSensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2fx"), PendingMouseSensitivity)));
	}
	MarkPendingDirty();
}

void ULSSettingsWidget::HandleADSSensitivityChanged(float NewValue)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	PendingADSSensitivity = FMath::Clamp(FMath::RoundToFloat(NewValue * 20.0f) / 20.0f, 0.2f, 1.5f);
	if (ADSSensitivityValueText)
	{
		ADSSensitivityValueText->SetText(FText::FromString(FString::Printf(TEXT("%.2fx"), PendingADSSensitivity)));
	}
	MarkPendingDirty();
}

void ULSSettingsWidget::HandleMasterVolumeChanged(float NewValue)
{
	if (bIsRefreshingUI)
	{
		return;
	}

	PendingMasterVolume = FMath::Clamp(FMath::RoundToFloat(NewValue * 20.0f) / 20.0f, 0.0f, 1.0f);
	if (MasterVolumeValueText)
	{
		MasterVolumeValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f%%"), PendingMasterVolume * 100.0f)));
	}
	MarkPendingDirty();
}

void ULSSettingsWidget::HandleResetDefaultsClicked()
{
	PendingWindowMode = EWindowMode::WindowedFullscreen;
	bPendingVSync = false;
	PendingFrameRateLimit = 0;
	PendingQualityPreset = 3;
	PendingScreenPercentage = 100.0f;
	PendingAntiAliasing = 4;
	bPendingMotionBlur = false;
	PendingMouseSensitivity = 1.0f;
	PendingADSSensitivity = 0.6f;
	PendingMasterVolume = 1.0f;

	if (const ULSGameUserSettings* Settings = ULSGameUserSettings::GetLSGameUserSettings())
	{
		const FIntPoint DesktopRes = Settings->GetDesktopResolution();
		const int32 FoundIdx = AvailableResolutions.IndexOfByKey(DesktopRes);
		if (FoundIdx != INDEX_NONE)
		{
			PendingResolutionIndex = FoundIdx;
		}
		else if (!AvailableResolutions.IsEmpty())
		{
			PendingResolutionIndex = AvailableResolutions.Num() - 1;
		}
	}

	RefreshVisualState();
	SetStatusMessage(FText::FromString(TEXT("已恢复默认配置，点击「应用并保存」生效")), LSSettingsColors::StatusWarn);
}

void ULSSettingsWidget::HandleApplyClicked()
{
	if (ULSGameUserSettings* Settings = ULSGameUserSettings::GetLSGameUserSettings())
	{
		Settings->SetFullscreenMode(PendingWindowMode);
		if (AvailableResolutions.IsValidIndex(PendingResolutionIndex))
		{
			Settings->SetScreenResolution(AvailableResolutions[PendingResolutionIndex]);
		}
		Settings->SetVSyncEnabled(bPendingVSync);
		Settings->SetFrameRateLimit(static_cast<float>(PendingFrameRateLimit));

		if (PendingQualityPreset >= 0 && PendingQualityPreset <= 3)
		{
			Settings->SetGraphicsQualityPreset(PendingQualityPreset);
		}
		Settings->SetScreenPercentageValue(PendingScreenPercentage);
		Settings->SetAntiAliasingMethod(PendingAntiAliasing);
		Settings->SetMotionBlurEnabled(bPendingMotionBlur);
		Settings->SetMouseSensitivity(PendingMouseSensitivity);
		Settings->SetADSSensitivityMultiplier(PendingADSSensitivity);
		Settings->SetMasterVolume(PendingMasterVolume);

		Settings->ApplyUserSettingsFromUI(GIsEditor);
	}

	SetStatusMessage(FText::FromString(TEXT("设置已应用并保存")), LSSettingsColors::StatusOk);
}

void ULSSettingsWidget::HandleCloseClicked()
{
	CloseSettingsPanel();
}

void ULSSettingsWidget::CloseSettingsPanel()
{
	SetVisibility(ESlateVisibility::Collapsed);
	OnSettingsClosed.Broadcast();
}
