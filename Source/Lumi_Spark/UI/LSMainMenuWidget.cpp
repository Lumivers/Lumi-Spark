#include "UI/LSMainMenuWidget.h"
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
#include "Components/Spacer.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/WidgetSwitcher.h"
#include "Core/LSGameInstance.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/SlateTypes.h"

namespace LSMenuColors
{
	static const FLinearColor BgDeep(0.025f, 0.032f, 0.055f, 1.0f);
	static const FLinearColor BgCard(0.055f, 0.072f, 0.115f, 0.94f);
	static const FLinearColor BgSubCard(0.038f, 0.048f, 0.078f, 0.92f);
	static const FLinearColor AccentCyan(0.18f, 0.72f, 0.86f, 1.0f);
	static const FLinearColor ActionTeal(0.14f, 0.62f, 0.50f, 1.0f);
	static const FLinearColor ActionBlue(0.16f, 0.42f, 0.68f, 1.0f);
	static const FLinearColor ActionGray(0.20f, 0.22f, 0.27f, 1.0f);
	static const FLinearColor ActionDanger(0.32f, 0.20f, 0.22f, 1.0f);
	static const FLinearColor TextPrimary(0.95f, 0.97f, 1.0f, 1.0f);
	static const FLinearColor TextSecondary(0.74f, 0.81f, 0.90f, 0.92f);
	static const FLinearColor TextMuted(0.54f, 0.60f, 0.68f, 0.85f);
}

void ULSMenuButtonProxy::InitProxy(ULSMainMenuWidget* InOwner, ELSMenuProxyAction InAction, int32 InValueIndex)
{
	OwnerWidget = InOwner;
	ActionKind = InAction;
	ValueIndex = InValueIndex;
}

void ULSMenuButtonProxy::HandleClicked()
{
	if (ULSMainMenuWidget* Owner = OwnerWidget.Get())
	{
		Owner->HandleProxyAction(ActionKind, ValueIndex);
	}
}

ULSMainMenuWidget::ULSMainMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

TSharedRef<SWidget> ULSMainMenuWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildMenuWidgetTree();
	}
	return Super::RebuildWidget();
}

void ULSMainMenuWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildMenuWidgetTree();
	}
}

void ULSMainMenuWidget::NativeConstruct()
{
	Super::NativeConstruct();

	PopulateMapCards();
	RefreshSelectionDisplay();
	SwitchToPage(0);
}

FReply ULSMainMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape && PageSwitcher && PageSwitcher->GetActiveWidgetIndex() == 1)
	{
		SwitchToPage(0);
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

ULSGameInstance* ULSMainMenuWidget::GetLSGameInstance() const
{
	return GetGameInstance<ULSGameInstance>();
}

UTextBlock* ULSMainMenuWidget::CreateTextBlock(const FText& Text, int32 FontSize, const FLinearColor& Color, bool bAutoWrap)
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

static void TintColorPreserveAlpha(const FLinearColor& Base, float Scale, FLinearColor& OutColor)
{
	OutColor = FLinearColor(
		FMath::Clamp(Base.R * Scale, 0.0f, 1.0f),
		FMath::Clamp(Base.G * Scale, 0.0f, 1.0f),
		FMath::Clamp(Base.B * Scale, 0.0f, 1.0f),
		Base.A);
}

void ULSMainMenuWidget::ApplyButtonColorStyle(UButton* Button, const FLinearColor& BaseColor, const FMargin& InPadding) const
{
	if (!Button)
	{
		return;
	}

	FLinearColor HoverColor;
	FLinearColor PressColor;
	TintColorPreserveAlpha(BaseColor, 1.26f, HoverColor);
	TintColorPreserveAlpha(BaseColor, 0.78f, PressColor);

	FButtonStyle Style;
	Style.SetNormal(FSlateColorBrush(BaseColor));
	Style.SetHovered(FSlateColorBrush(HoverColor));
	Style.SetPressed(FSlateColorBrush(PressColor));
	Style.SetDisabled(FSlateColorBrush(FLinearColor(0.10f, 0.12f, 0.15f, 0.75f)));
	Style.SetNormalPadding(InPadding);
	Style.SetPressedPadding(FMargin(InPadding.Left, InPadding.Top + 1.0f, InPadding.Right, FMath::Max(0.0f, InPadding.Bottom - 1.0f)));
	Button->SetStyle(Style);
}

UButton* ULSMainMenuWidget::CreateActionButton(const FName& ButtonName, const FText& Label, const FLinearColor& BaseColor, int32 FontSize, const FMargin& InPadding)
{
	UButton* Btn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), ButtonName);
	ApplyButtonColorStyle(Btn, BaseColor, InPadding);

	UTextBlock* LabelBlock = CreateTextBlock(Label, FontSize, LSMenuColors::TextPrimary);
	LabelBlock->SetJustification(ETextJustify::Center);
	Btn->SetContent(LabelBlock);
	return Btn;
}

void ULSMainMenuWidget::BuildMenuWidgetTree()
{
	UCanvasPanel* RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MenuRootCanvas"));
	WidgetTree->RootWidget = RootCanvas;

	// 全屏深色背景底板
	UBorder* Backdrop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("MenuBackdrop"));
	Backdrop->SetBrush(FSlateColorBrush(FLinearColor::White));
	Backdrop->SetBrushColor(LSMenuColors::BgDeep);
	if (UCanvasPanelSlot* BgSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		BgSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BgSlot->SetOffsets(FMargin(0.0f));
	}

	// 顶部强调细线
	USizeBox* TopStripeSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	TopStripeSize->SetHeightOverride(4.0f);
	UBorder* TopStripe = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	TopStripe->SetBrush(FSlateColorBrush(FLinearColor::White));
	TopStripe->SetBrushColor(LSMenuColors::AccentCyan);
	TopStripeSize->SetContent(TopStripe);
	if (UCanvasPanelSlot* StripeSlot = RootCanvas->AddChildToCanvas(TopStripeSize))
	{
		StripeSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
		StripeSlot->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
		StripeSlot->SetZOrder(2);
	}

	// 主界面双页切换器（标题页 / 选关页）
	PageSwitcher = WidgetTree->ConstructWidget<UWidgetSwitcher>(UWidgetSwitcher::StaticClass(), TEXT("MenuPageSwitcher"));
	PageSwitcher->AddChild(BuildTitlePage());
	PageSwitcher->AddChild(BuildLevelSelectPage());

	if (UCanvasPanelSlot* SwitchSlot = RootCanvas->AddChildToCanvas(PageSwitcher))
	{
		SwitchSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		SwitchSlot->SetOffsets(FMargin(0.0f));
		SwitchSlot->SetZOrder(1);
	}
}

UWidget* ULSMainMenuWidget::BuildTitlePage()
{
	UCanvasPanel* PageCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TitlePage"));

	UBorder* HeroCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	HeroCard->SetBrush(FSlateColorBrush(FLinearColor::White));
	HeroCard->SetBrushColor(LSMenuColors::BgCard);
	HeroCard->SetPadding(FMargin(64.0f, 52.0f));

	UVerticalBox* VBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	UTextBlock* Eyebrow = CreateTextBlock(FText::FromString(TEXT("PROJECT // LUMI SPARK · EXTRACTION PROTOTYPE")), 12, LSMenuColors::AccentCyan);
	Eyebrow->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(Eyebrow))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}

	UTextBlock* MainTitle = CreateTextBlock(FText::FromString(TEXT("LUMI SPARK  ·  孤星蚀光")), 40, LSMenuColors::TextPrimary);
	MainTitle->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(MainTitle))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	UTextBlock* SubTitle = CreateTextBlock(FText::FromString(TEXT("第三人称元素反应搜打撤 · Win64 独立可执行版")), 16, LSMenuColors::TextSecondary);
	SubTitle->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(SubTitle))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 36.0f));
	}

	USizeBox* StartBtnSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	StartBtnSize->SetWidthOverride(320.0f);
	UButton* StartBtn = CreateActionButton(FName("Btn_TitleStart"), FText::FromString(TEXT("开始行动 · 选择战区")), LSMenuColors::ActionTeal, 18, FMargin(28.0f, 14.0f));
	StartBtn->OnClicked.AddDynamic(this, &ULSMainMenuWidget::HandleStartButtonClicked);
	StartBtnSize->SetContent(StartBtn);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(StartBtnSize))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 14.0f));
	}

	USizeBox* QuitBtnSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	QuitBtnSize->SetWidthOverride(320.0f);
	UButton* QuitBtn = CreateActionButton(FName("Btn_TitleQuit"), FText::FromString(TEXT("退出游戏")), LSMenuColors::ActionDanger, 15, FMargin(24.0f, 11.0f));
	QuitBtn->OnClicked.AddDynamic(this, &ULSMainMenuWidget::HandleQuitGameClicked);
	QuitBtnSize->SetContent(QuitBtn);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(QuitBtnSize))
	{
		S->SetHorizontalAlignment(HAlign_Center);
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 26.0f));
	}

	UTextBlock* FooterHint = CreateTextBlock(
		FText::FromString(TEXT("提示：进入战区选择后可查看操作说明并设置威胁评级")),
		12,
		LSMenuColors::TextMuted);
	FooterHint->SetJustification(ETextJustify::Center);
	if (UVerticalBoxSlot* S = VBox->AddChildToVerticalBox(FooterHint))
	{
		S->SetHorizontalAlignment(HAlign_Center);
	}

	HeroCard->SetContent(VBox);
	if (UCanvasPanelSlot* CardSlot = PageCanvas->AddChildToCanvas(HeroCard))
	{
		CardSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CardSlot->SetAutoSize(true);
	}

	return PageCanvas;
}

UWidget* ULSMainMenuWidget::BuildLevelSelectPage()
{
	UCanvasPanel* PageCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("LevelSelectPage"));

	UBorder* OuterFrame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	OuterFrame->SetBrush(FSlateColorBrush(FLinearColor::White));
	OuterFrame->SetBrushColor(LSMenuColors::BgCard);
	OuterFrame->SetPadding(FMargin(36.0f, 30.0f));

	UVerticalBox* RootVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	// 顶部页眉
	UHorizontalBox* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* PageTitle = CreateTextBlock(FText::FromString(TEXT("战区调度终端  ·  STAGE & HAZARD SELECT")), 22, LSMenuColors::TextPrimary);
	if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(PageTitle))
	{
		S->SetVerticalAlignment(VAlign_Center);
	}
	USpacer* HeaderSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(HeaderSpacer))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	UTextBlock* EscHint = CreateTextBlock(FText::FromString(TEXT("[Esc] 返回标题")), 12, LSMenuColors::TextMuted);
	if (UHorizontalBoxSlot* S = HeaderRow->AddChildToHorizontalBox(EscHint))
	{
		S->SetVerticalAlignment(VAlign_Center);
	}
	if (UVerticalBoxSlot* S = RootVBox->AddChildToVerticalBox(HeaderRow))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 20.0f));
	}

	// 中部左右双栏：左侧战区列表 + 右侧简报与威胁选择器
	UHorizontalBox* BodyRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	// 左栏（战区列表）
	USizeBox* LeftSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	LeftSize->SetWidthOverride(330.0f);
	LeftSize->SetHeightOverride(410.0f);
	UBorder* LeftCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	LeftCard->SetBrush(FSlateColorBrush(FLinearColor::White));
	LeftCard->SetBrushColor(LSMenuColors::BgSubCard);
	LeftCard->SetPadding(FMargin(14.0f, 14.0f));

	UVerticalBox* LeftVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* ListHeader = CreateTextBlock(FText::FromString(TEXT("可选行动区域")), 13, LSMenuColors::AccentCyan);
	if (UVerticalBoxSlot* S = LeftVBox->AddChildToVerticalBox(ListHeader))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}
	MapListScrollBox = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("MapListScrollBox"));
	if (UVerticalBoxSlot* S = LeftVBox->AddChildToVerticalBox(MapListScrollBox))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	LeftCard->SetContent(LeftVBox);
	LeftSize->SetContent(LeftCard);
	if (UHorizontalBoxSlot* S = BodyRow->AddChildToHorizontalBox(LeftSize))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 22.0f, 0.0f));
	}

	// 右栏（简报 + 威胁分级 + 键位说明）
	USizeBox* RightSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	RightSize->SetWidthOverride(560.0f);
	RightSize->SetHeightOverride(410.0f);
	UBorder* RightCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	RightCard->SetBrush(FSlateColorBrush(FLinearColor::White));
	RightCard->SetBrushColor(LSMenuColors::BgSubCard);
	RightCard->SetPadding(FMargin(24.0f, 20.0f));

	UVerticalBox* RightVBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	DetailRegionCodeText = CreateTextBlock(FText::FromString(TEXT("REGION 01")), 12, LSMenuColors::AccentCyan);
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(DetailRegionCodeText))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	DetailTitleText = CreateTextBlock(FText::FromString(TEXT("战区名称")), 24, LSMenuColors::TextPrimary);
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(DetailTitleText))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
	}

	DetailDescText = CreateTextBlock(FText::GetEmpty(), 13, LSMenuColors::TextSecondary, true);
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(DetailDescText))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	}

	UTextBlock* HazardHeader = CreateTextBlock(FText::FromString(TEXT("威胁评级 · HAZARD DIFFICULTY")), 13, LSMenuColors::AccentCyan);
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(HazardHeader))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	UHorizontalBox* HazardRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	static const ELSHazardDifficulty HazardValues[4] = {
		ELSHazardDifficulty::Low,
		ELSHazardDifficulty::Medium,
		ELSHazardDifficulty::Hard,
		ELSHazardDifficulty::Extreme
	};
	static const TCHAR* HazardShortLabels[4] = { TEXT("低危"), TEXT("中等"), TEXT("困难"), TEXT("高危") };

	HazardButtons.Reset();
	for (int32 i = 0; i < 4; ++i)
	{
		const FName BtnName(*FString::Printf(TEXT("Btn_Hazard_%d"), i));
		UButton* HazardBtn = CreateActionButton(BtnName, FText::FromString(HazardShortLabels[i]), LSMenuColors::ActionGray, 14, FMargin(18.0f, 8.0f));
		ULSMenuButtonProxy* Proxy = NewObject<ULSMenuButtonProxy>(this);
		Proxy->InitProxy(this, ELSMenuProxyAction::SelectHazard, static_cast<int32>(HazardValues[i]));
		ActionProxies.Add(Proxy);
		HazardBtn->OnClicked.AddDynamic(Proxy, &ULSMenuButtonProxy::HandleClicked);

		HazardButtons.Add(HazardBtn);
		if (UHorizontalBoxSlot* S = HazardRow->AddChildToHorizontalBox(HazardBtn))
		{
			S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			S->SetPadding(FMargin(0.0f, 0.0f, (i < 3) ? 8.0f : 0.0f, 0.0f));
		}
	}
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(HazardRow))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 8.0f));
	}

	DetailHazardBriefText = CreateTextBlock(FText::GetEmpty(), 12, LSMenuColors::TextMuted, true);
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(DetailHazardBriefText))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 18.0f));
	}

	USpacer* RightSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	if (UVerticalBoxSlot* S = RightVBox->AddChildToVerticalBox(RightSpacer))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	// 基础操作说明栏（仅列出当前已实际绑定可用的键位）
	UBorder* ControlsCard = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	ControlsCard->SetBrush(FSlateColorBrush(FLinearColor::White));
	ControlsCard->SetBrushColor(FLinearColor(0.025f, 0.035f, 0.055f, 0.90f));
	ControlsCard->SetPadding(FMargin(14.0f, 10.0f));
	UTextBlock* ControlsText = CreateTextBlock(
		FText::FromString(TEXT("当前实装操作：\nWASD 移动 · Shift 疾跑 · Space 跳跃 · Ctrl 下蹲\n左键射击 · 右键瞄准 · 1/2 冰火切枪 · R 换弹 · E / G 聚怪手雷 · F 补给/交互 · Esc 暂停")),
		12,
		LSMenuColors::TextSecondary,
		true);
	ControlsCard->SetContent(ControlsText);
	RightVBox->AddChildToVerticalBox(ControlsCard);

	RightCard->SetContent(RightVBox);
	RightSize->SetContent(RightCard);
	BodyRow->AddChildToHorizontalBox(RightSize);

	if (UVerticalBoxSlot* S = RootVBox->AddChildToVerticalBox(BodyRow))
	{
		S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 22.0f));
	}

	// 底部操作按钮行
	UHorizontalBox* FooterRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UButton* BackBtn = CreateActionButton(FName("Btn_BackToTitle"), FText::FromString(TEXT("← 返回标题页")), LSMenuColors::ActionGray, 15, FMargin(22.0f, 11.0f));
	BackBtn->OnClicked.AddDynamic(this, &ULSMainMenuWidget::HandleBackToTitleClicked);
	FooterRow->AddChildToHorizontalBox(BackBtn);

	USpacer* FooterSpacer = WidgetTree->ConstructWidget<USpacer>(USpacer::StaticClass());
	if (UHorizontalBoxSlot* S = FooterRow->AddChildToHorizontalBox(FooterSpacer))
	{
		S->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	LaunchRaidButton = CreateActionButton(FName("Btn_LaunchRaid"), FText::FromString(TEXT("部署出击 · ENTER RAID →")), LSMenuColors::ActionTeal, 17, FMargin(34.0f, 12.0f));
	LaunchRaidButton->OnClicked.AddDynamic(this, &ULSMainMenuWidget::HandleLaunchRaidClicked);
	FooterRow->AddChildToHorizontalBox(LaunchRaidButton);

	RootVBox->AddChildToVerticalBox(FooterRow);
	OuterFrame->SetContent(RootVBox);

	if (UCanvasPanelSlot* FrameSlot = PageCanvas->AddChildToCanvas(OuterFrame))
	{
		FrameSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
		FrameSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		FrameSlot->SetAutoSize(true);
	}

	return PageCanvas;
}

void ULSMainMenuWidget::PopulateMapCards()
{
	if (!MapListScrollBox)
	{
		return;
	}

	MapListScrollBox->ClearChildren();
	MapCardWidgets.Reset();
	MapCardProxies.Reset();

	const ULSGameInstance* GI = GetLSGameInstance();
	if (!GI)
	{
		return;
	}

	const TArray<FLSRaidMapInfo>& Maps = GI->GetAvailableMaps();
	for (int32 i = 0; i < Maps.Num(); ++i)
	{
		const FLSRaidMapInfo& Info = Maps[i];

		UBorder* CardBorder = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		CardBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
		CardBorder->SetBrushColor(FLinearColor(0.07f, 0.09f, 0.14f, 0.90f));
		CardBorder->SetPadding(FMargin(0.0f));

		UButton* SelectBtn = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass());
		ApplyButtonColorStyle(SelectBtn, FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), FMargin(0.0f));
		SelectBtn->SetIsEnabled(Info.bIsUnlocked);

		ULSMenuButtonProxy* Proxy = NewObject<ULSMenuButtonProxy>(this);
		Proxy->InitProxy(this, ELSMenuProxyAction::SelectMap, i);
		MapCardProxies.Add(Proxy);
		SelectBtn->OnClicked.AddDynamic(Proxy, &ULSMenuButtonProxy::HandleClicked);

		UHorizontalBox* CardRow = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

		USizeBox* StripSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		StripSize->SetWidthOverride(5.0f);
		StripSize->SetHeightOverride(58.0f);
		UBorder* AccentStrip = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		AccentStrip->SetBrush(FSlateColorBrush(FLinearColor::White));
		AccentStrip->SetBrushColor(Info.ThemeColor);
		StripSize->SetContent(AccentStrip);
		if (UHorizontalBoxSlot* S = CardRow->AddChildToHorizontalBox(StripSize))
		{
			S->SetPadding(FMargin(0.0f, 0.0f, 12.0f, 0.0f));
		}

		UVerticalBox* TextCol = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
		const FText StatusLabel = Info.bIsUnlocked ? FText::FromString(TEXT("READY · 可出击")) : FText::FromString(TEXT("LOCKED · 开发中"));
		UTextBlock* StatusText = CreateTextBlock(StatusLabel, 11, Info.bIsUnlocked ? Info.ThemeColor : LSMenuColors::TextMuted);
		if (UVerticalBoxSlot* S = TextCol->AddChildToVerticalBox(StatusText))
		{
			S->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 3.0f));
		}

		UTextBlock* TitleText = CreateTextBlock(Info.DisplayName, 15, Info.bIsUnlocked ? LSMenuColors::TextPrimary : LSMenuColors::TextMuted);
		TextCol->AddChildToVerticalBox(TitleText);

		if (UHorizontalBoxSlot* S = CardRow->AddChildToHorizontalBox(TextCol))
		{
			S->SetVerticalAlignment(VAlign_Center);
			S->SetPadding(FMargin(0.0f, 6.0f, 12.0f, 6.0f));
		}

		SelectBtn->SetContent(CardRow);
		CardBorder->SetContent(SelectBtn);

		if (UScrollBoxSlot* ScrollSlot = Cast<UScrollBoxSlot>(MapListScrollBox->AddChild(CardBorder)))
		{
			ScrollSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 10.0f));
		}

		FLSMenuMapCardWidgets Entry;
		Entry.CardBorder = CardBorder;
		Entry.AccentStrip = AccentStrip;
		Entry.SelectButton = SelectBtn;
		Entry.StatusText = StatusText;
		Entry.TitleText = TitleText;
		Entry.bUnlocked = Info.bIsUnlocked;
		Entry.ThemeColor = Info.ThemeColor;
		MapCardWidgets.Add(Entry);
	}
}

void ULSMainMenuWidget::RefreshSelectionDisplay()
{
	const ULSGameInstance* GI = GetLSGameInstance();
	if (!GI)
	{
		return;
	}

	const int32 SelectedIdx = GI->GetSelectedMapIndex();
	for (int32 i = 0; i < MapCardWidgets.Num(); ++i)
	{
		const FLSMenuMapCardWidgets& Card = MapCardWidgets[i];
		const bool bIsSelected = (i == SelectedIdx);
		if (Card.CardBorder)
		{
			Card.CardBorder->SetBrushColor(bIsSelected
				? FLinearColor(0.11f, 0.17f, 0.25f, 0.96f)
				: (Card.bUnlocked ? FLinearColor(0.065f, 0.082f, 0.125f, 0.90f) : FLinearColor(0.045f, 0.052f, 0.075f, 0.65f)));
		}
		if (Card.AccentStrip)
		{
			Card.AccentStrip->SetBrushColor(bIsSelected
				? Card.ThemeColor
				: FLinearColor(Card.ThemeColor.R * 0.45f, Card.ThemeColor.G * 0.45f, Card.ThemeColor.B * 0.45f, 0.65f));
		}
	}

	FLSRaidMapInfo SelectedMap;
	const bool bHasValidMap = GI->GetSelectedMapInfo(SelectedMap);
	if (bHasValidMap)
	{
		if (DetailRegionCodeText) DetailRegionCodeText->SetText(SelectedMap.RegionCode);
		if (DetailTitleText) DetailTitleText->SetText(SelectedMap.DisplayName);
		if (DetailDescText) DetailDescText->SetText(SelectedMap.Description);
	}
	if (LaunchRaidButton)
	{
		LaunchRaidButton->SetIsEnabled(bHasValidMap && SelectedMap.bIsUnlocked && !SelectedMap.LevelPath.IsNone());
	}

	const ELSHazardDifficulty SelectedHazard = GI->GetSelectedHazard();
	for (int32 i = 0; i < HazardButtons.Num(); ++i)
	{
		if (UButton* Btn = HazardButtons[i])
		{
			const bool bIsActive = (i == static_cast<int32>(SelectedHazard));
			ApplyButtonColorStyle(Btn, bIsActive ? LSMenuColors::ActionBlue : LSMenuColors::ActionGray, FMargin(18.0f, 8.0f));
		}
	}

	if (DetailHazardBriefText)
	{
		const FString BriefStr = FString::Printf(TEXT("%s：%s"),
			*ULSGameInstance::GetHazardDisplayName(SelectedHazard).ToString(),
			*ULSGameInstance::GetHazardBrief(SelectedHazard).ToString());
		DetailHazardBriefText->SetText(FText::FromString(BriefStr));
	}
}

void ULSMainMenuWidget::HandleProxyAction(ELSMenuProxyAction ActionKind, int32 ValueIndex)
{
	ULSGameInstance* GI = GetLSGameInstance();
	if (!GI)
	{
		return;
	}

	if (ActionKind == ELSMenuProxyAction::SelectMap)
	{
		GI->SelectMapByIndex(ValueIndex);
	}
	else if (ActionKind == ELSMenuProxyAction::SelectHazard)
	{
		GI->SelectHazardDifficulty(static_cast<ELSHazardDifficulty>(ValueIndex));
	}

	RefreshSelectionDisplay();
}

void ULSMainMenuWidget::SwitchToPage(int32 PageIndex)
{
	if (PageSwitcher)
	{
		PageSwitcher->SetActiveWidgetIndex(FMath::Clamp(PageIndex, 0, 1));
	}
}

void ULSMainMenuWidget::HandleStartButtonClicked()
{
	SwitchToPage(1);
}

void ULSMainMenuWidget::HandleBackToTitleClicked()
{
	SwitchToPage(0);
}

void ULSMainMenuWidget::HandleLaunchRaidClicked()
{
	if (ULSGameInstance* GI = GetLSGameInstance())
	{
		GI->LaunchSelectedRaid(this);
	}
}

void ULSMainMenuWidget::HandleQuitGameClicked()
{
	UKismetSystemLibrary::QuitGame(this, GetOwningPlayer(), EQuitPreference::Quit, false);
}
