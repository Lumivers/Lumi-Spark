#include "LSUHDWidget.h"
#include "UI/LSSettingsWidget.h"
#include "Weapon/LSWeaponBase.h"
#include "Weapon/LSWeaponComponent.h"
#include "Weapon/LSThrowableComponent.h"
#include "Core/LSEventBus.h"
#include "Core/LSGameState.h"
#include "Core/LSPlayerController.h"
#include "Enemy/LSEnemyBase.h"
#include "Enemy/LSEnemySpawner.h"
#include "EngineUtils.h"
#include "Extraction/ALSExtractionPoint.h"
#include "Extraction/LSAmmoSupplyPoint.h"
#include "Extraction/LSDefenseCore.h"
#include "Kismet/GameplayStatics.h"
#include "Character/LSCharacterBase.h"
#include "Character/LSCameraComponent.h"
#include "Character/LSHealthComponent.h"
#include "Character/LSStaminaComponent.h"
#include "Character/LSEnergyComponent.h"
#include "Character/LSSkillComponent.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/SizeBox.h"
#include "Components/Spacer.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Extraction/LSExtractionTypes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/SlateTypes.h"
#include "InputCoreTypes.h"

ULSHUDWidget::ULSHUDWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 默认元素跳字色板与反应中文前缀（全部暴露于 WBP_LSUHD 蓝图细节面板可自由调整）
	ElementDamagePopColors.Add(LSTags::TAG_Element_Cryo, FLinearColor(0.45f, 0.92f, 1.0f, 1.0f));
	ElementDamagePopColors.Add(LSTags::TAG_Element_Pyro, FLinearColor(1.0f, 0.48f, 0.16f, 1.0f));
	ElementDamagePopColors.Add(LSTags::TAG_Element_Electro, FLinearColor(0.78f, 0.44f, 1.0f, 1.0f));
	ElementDamagePopColors.Add(LSTags::TAG_Element_Hydro, FLinearColor(0.20f, 0.68f, 1.0f, 1.0f));
	ElementDamagePopColors.Add(LSTags::TAG_Element_Anemo, FLinearColor(0.35f, 0.95f, 0.78f, 1.0f));
	ElementDamagePopColors.Add(LSTags::TAG_Element_Geo, FLinearColor(1.0f, 0.82f, 0.24f, 1.0f));

	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Melt, FText::FromString(TEXT("融化")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Vaporize, FText::FromString(TEXT("蒸发")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Overload, FText::FromString(TEXT("超载")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Superconduct, FText::FromString(TEXT("超导")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Shatter, FText::FromString(TEXT("碎裂")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_Freeze, FText::FromString(TEXT("冻结")));
	ReactionDisplayNames.Add(LSTags::TAG_Reaction_ElectroCharged, FText::FromString(TEXT("感电")));

	// 右下角武器栏元素色标与简字默认样式
	auto AddElementStyle = [this](const FGameplayTag& Tag, const TCHAR* Label, const FLinearColor& Tint, const FLinearColor& Bg)
	{
		FLSElementAuraBadgeStyle Style;
		Style.DisplayLabel = FText::FromString(Label);
		Style.TintColor = Tint;
		Style.BackgroundColor = Bg;
		WeaponElementStyles.Add(Tag, MoveTemp(Style));
	};
	AddElementStyle(LSTags::TAG_Element_Cryo, TEXT("冰"), FLinearColor(0.45f, 0.93f, 1.0f, 1.0f), FLinearColor(0.06f, 0.18f, 0.28f, 0.95f));
	AddElementStyle(LSTags::TAG_Element_Pyro, TEXT("火"), FLinearColor(1.0f, 0.48f, 0.16f, 1.0f), FLinearColor(0.28f, 0.08f, 0.03f, 0.95f));
	AddElementStyle(LSTags::TAG_Element_Electro, TEXT("雷"), FLinearColor(0.80f, 0.46f, 1.0f, 1.0f), FLinearColor(0.18f, 0.07f, 0.28f, 0.95f));
	AddElementStyle(LSTags::TAG_Element_Hydro, TEXT("水"), FLinearColor(0.24f, 0.70f, 1.0f, 1.0f), FLinearColor(0.05f, 0.14f, 0.28f, 0.95f));
	AddElementStyle(LSTags::TAG_Element_Anemo, TEXT("风"), FLinearColor(0.36f, 0.95f, 0.78f, 1.0f), FLinearColor(0.05f, 0.20f, 0.16f, 0.95f));
	AddElementStyle(LSTags::TAG_Element_Geo, TEXT("岩"), FLinearColor(1.0f, 0.82f, 0.24f, 1.0f), FLinearColor(0.22f, 0.16f, 0.04f, 0.95f));

	WeaponTypeFallbackLabels.Add(LSTags::TAG_Weapon_Type_Rifle, FText::FromString(TEXT("步枪")));
	WeaponTypeFallbackLabels.Add(LSTags::TAG_Weapon_Type_Launcher, FText::FromString(TEXT("榴弹")));
	WeaponTypeFallbackLabels.Add(LSTags::TAG_Weapon_Type_Shotgun, FText::FromString(TEXT("霰弹")));
	WeaponTypeFallbackLabels.Add(LSTags::TAG_Weapon_Type_SMG, FText::FromString(TEXT("冲锋")));
	WeaponTypeFallbackLabels.Add(LSTags::TAG_Weapon_Type_Sniper, FText::FromString(TEXT("狙击")));
}

void ULSHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();
	
	// 彻底解决开局米字准星 Bug：命中标记 HitMarker 开局必须显式折叠隐藏
	if (HitMarker_Image)
	{
		HitMarker_Image->SetVisibility(ESlateVisibility::Collapsed);
		HitMarker_Image->SetRenderOpacity(0.0f);
	}

	// 自动配置或接管四向分体准星线条、撤离/交互 HUD、波次方位栏、底部血条、双武器栏及菜单遮罩
	SetupCrosshairLines();
	SetupExtractionHUD();
	SetupObjectiveHUD();
	SetupInteractHUD();
	SetupCombatHUD();
	SetupMenuOverlays();

	// 无论 Pawn 是否已完成附身，先订阅全局事件总线，避免开局时序差漏订阅
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnDamageDealt.AddDynamic(this, &ULSHUDWidget::HandleDamageDealt);
		EventBus->OnEnemyKilled.AddDynamic(this, &ULSHUDWidget::HandleEnemyKilled);
		EventBus->OnRaidWiped.AddDynamic(this, &ULSHUDWidget::HandleGlobalRaidWiped);
	}

	APawn* OwningPawn = GetOwningPlayerPawn();
	if (!OwningPawn) return;

	if (ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(OwningPawn))
	{
		BindToCharacter(LSChar);
	}
	else
	{
		CachedWeaponComp = OwningPawn->FindComponentByClass<ULSWeaponComponent>();
		if (CachedWeaponComp)
		{
			CachedWeaponComp->OnWeaponChanged.AddDynamic(this, &ULSHUDWidget::HandleWeaponChanged);
			BindToWeapon(CachedWeaponComp->GetCurrentWeapon());
			RefreshWeaponSlots();
		}
	}
}

void ULSHUDWidget::NativeDestruct()
{
	UnbindWeaponSlotListeners();

	if (BoundCharacter)
	{
		BoundCharacter->OnCharacterHitFeedback.RemoveDynamic(this, &ULSHUDWidget::HandlePlayerHitFeedback);
	}
	if (CachedWeaponComp)
	{
		CachedWeaponComp->OnWeaponChanged.RemoveDynamic(this, &ULSHUDWidget::HandleWeaponChanged);
	}
	if (BoundStaminaComp)
	{
		BoundStaminaComp->OnStaminaChanged.RemoveDynamic(this, &ULSHUDWidget::HandleStaminaChanged);
		BoundStaminaComp->OnStaminaExhausted.RemoveDynamic(this, &ULSHUDWidget::HandleStaminaExhausted);
	}
	if (BoundThrowableComp)
	{
		BoundThrowableComp->OnGrenadeCountChanged.RemoveDynamic(this, &ULSHUDWidget::HandleGrenadeCountChanged);
	}
	if (CurrentBoundWeapon)
	{
		CurrentBoundWeapon->OnAmmoChanged.RemoveDynamic(this, &ULSHUDWidget::HandleAmmoChanged);
	}
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnDamageDealt.RemoveDynamic(this, &ULSHUDWidget::HandleDamageDealt);
		EventBus->OnEnemyKilled.RemoveDynamic(this, &ULSHUDWidget::HandleEnemyKilled);
		EventBus->OnRaidWiped.RemoveDynamic(this, &ULSHUDWidget::HandleGlobalRaidWiped);
	}
	for (UButton* Btn : RegisteredMenuButtons)
	{
		if (Btn)
		{
			Btn->OnClicked.RemoveAll(this);
		}
	}
	RegisteredMenuButtons.Empty();
	
	Super::NativeDestruct();
}

void ULSHUDWidget::SetupCrosshairLines()
{
	// 1. 折叠旧的单张缩放十字贴图与旧单图静态 HitMarker，避免双重叠影割裂
	if (Crosshair_Image)
	{
		Crosshair_Image->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (HitMarker_Image)
	{
		HitMarker_Image->SetVisibility(ESlateVisibility::Collapsed);
		HitMarker_Image->SetRenderOpacity(0.0f);
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return;
	}

	// 创建单根线条 Image 的通用辅助函数
	auto CreateLineImage = [this, RootCanvas](FName InName, const FVector2D& InSize, int32 InZOrder) -> UImage*
	{
		UImage* LineImg = NewObject<UImage>(this, InName);
		if (!LineImg) return nullptr;

		LineImg->SetColorAndOpacity(CrosshairColor);

		if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(LineImg))
		{
			PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f, 0.5f, 0.5f));
			PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			PanelSlot->SetPosition(FVector2D::ZeroVector);
			PanelSlot->SetSize(InSize);
			PanelSlot->SetZOrder(InZOrder);
		}
		return LineImg;
	};

	// 2. 装配正向准星线条（若蓝图未手动绑定则自动生成，若已绑定则更新尺寸）
	if (!Crosshair_Top && !Crosshair_Bottom && !Crosshair_Left && !Crosshair_Right)
	{
		// 上下垂直线：宽 = LineThickness (2px), 高 = LineLength (20px)
		Crosshair_Top = CreateLineImage(FName("Auto_Crosshair_Top"), FVector2D(LineThickness, LineLength), 0);
		Crosshair_Bottom = CreateLineImage(FName("Auto_Crosshair_Bottom"), FVector2D(LineThickness, LineLength), 0);

		// 左右水平线：宽 = LineLength (20px), 高 = LineThickness (2px)
		Crosshair_Left = CreateLineImage(FName("Auto_Crosshair_Left"), FVector2D(LineLength, LineThickness), 0);
		Crosshair_Right = CreateLineImage(FName("Auto_Crosshair_Right"), FVector2D(LineLength, LineThickness), 0);

		// 中心小点 (ZOrder 1)
		Crosshair_CenterDot = CreateLineImage(FName("Auto_Crosshair_Dot"), FVector2D(CenterDotSize, CenterDotSize), 1);
		if (Crosshair_CenterDot)
		{
			Crosshair_CenterDot->SetVisibility(bShowCenterDot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}
	else
	{
		// 确保已绑定的正向线条几何尺寸同步最新设定
		if (Crosshair_Top) if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Crosshair_Top->Slot)) CanvasSlot->SetSize(FVector2D(LineThickness, LineLength));
		if (Crosshair_Bottom) if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Crosshair_Bottom->Slot)) CanvasSlot->SetSize(FVector2D(LineThickness, LineLength));
		if (Crosshair_Left) if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Crosshair_Left->Slot)) CanvasSlot->SetSize(FVector2D(LineLength, LineThickness));
		if (Crosshair_Right) if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Crosshair_Right->Slot)) CanvasSlot->SetSize(FVector2D(LineLength, LineThickness));
	}

	// 3. 装配对角 45° 命中标记 HitMarker 线条（若蓝图未手动绑定则自动生成，ZOrder 2 位于顶层）
	if (!HitMarker_TL && !HitMarker_TR && !HitMarker_BL && !HitMarker_BR)
	{
		auto CreateHitMarkerLine = [&](FName InName, float AngleDeg) -> UImage*
		{
			UImage* TickImg = CreateLineImage(InName, FVector2D(HitMarkerLineThickness, HitMarkerLineLength), 2);
			if (TickImg)
			{
				TickImg->SetRenderTransformAngle(AngleDeg);
				TickImg->SetVisibility(ESlateVisibility::Collapsed);
			}
			return TickImg;
		};

		HitMarker_TL = CreateHitMarkerLine(FName("Auto_HitMarker_TL"), -45.0f);
		HitMarker_TR = CreateHitMarkerLine(FName("Auto_HitMarker_TR"), 45.0f);
		HitMarker_BL = CreateHitMarkerLine(FName("Auto_HitMarker_BL"), 45.0f);
		HitMarker_BR = CreateHitMarkerLine(FName("Auto_HitMarker_BR"), -45.0f);
	}
	else
	{
		auto EnsureHitMarkerLine = [this](UWidget* TickWidget, float AngleDeg)
		{
			if (!TickWidget) return;
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(TickWidget->Slot))
			{
				CanvasSlot->SetSize(FVector2D(HitMarkerLineThickness, HitMarkerLineLength));
			}
			TickWidget->SetRenderTransformAngle(AngleDeg);
			TickWidget->SetVisibility(ESlateVisibility::Collapsed);
		};
		EnsureHitMarkerLine(HitMarker_TL, -45.0f);
		EnsureHitMarkerLine(HitMarker_TR, 45.0f);
		EnsureHitMarkerLine(HitMarker_BL, 45.0f);
		EnsureHitMarkerLine(HitMarker_BR, -45.0f);
	}
}

void ULSHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// 1. 获取当前绑定的武器连射散布比例
	float FiringSpreadRatio = 0.0f;
	if (CurrentBoundWeapon)
	{
		FiringSpreadRatio = CurrentBoundWeapon->GetSpreadRatio();
	}

	// 自动容错获取当前控制的角色并在首次发现时自动完成完整组件绑定
	if (!BoundCharacter)
	{
		if (ALSCharacterBase* FoundChar = Cast<ALSCharacterBase>(GetOwningPlayerPawn()))
		{
			BindToCharacter(FoundChar);
		}
	}

	// 若主副武器是服务端异步复制生成的，检测到槽位指针变化时自动补齐绑定并刷新右下角武器栏
	if (bEnableProceduralCombatHUD && CachedWeaponComp)
	{
		if (BoundSlotWeapons[0].Get() != CachedWeaponComp->GetPrimaryWeapon()
			|| BoundSlotWeapons[1].Get() != CachedWeaponComp->GetSecondaryWeapon()
			|| CurrentBoundWeapon != CachedWeaponComp->GetCurrentWeapon())
		{
			RefreshWeaponSlots();
		}
	}

	// 2. 检测角色状态（开镜、水平跑动速度、滞空、蹲伏）
	bool bIsADS = false;
	float MoveRatio = 0.0f;
	bool bIsInAir = false;
	bool bIsCrouched = false;

	if (BoundCharacter)
	{
		if (ULSCameraComponent* Cam = BoundCharacter->GetCameraComponent())
		{
			bIsADS = Cam->IsADS();
		}

		// 计算角色水平移动速度比例（仅取 X/Y 轴速度，避免起伏下落干扰速度计）
		const float HorizontalSpeed = BoundCharacter->GetVelocity().Size2D();
		MoveRatio = FMath::Clamp(HorizontalSpeed / FMath::Max(1.0f, MaxMovementSpreadSpeed), 0.0f, 1.0f);

		if (UCharacterMovementComponent* MoveComp = BoundCharacter->GetCharacterMovement())
		{
			bIsInAir = MoveComp->IsFalling();
			bIsCrouched = MoveComp->IsCrouching();
		}
	}

	// 3. 基础静止间距与连射热度扩散（依据当前武器准星形态统一切换参数）：
	const ELSCrosshairStyle ActiveStyle = CurrentBoundWeapon ? CurrentBoundWeapon->GetCrosshairStyle() : ELSCrosshairStyle::ClassicCross;
	float ActiveHipBase = HipfireBaseSpreadGap;
	float ActiveHipMax = HipfireMaxSpreadGap;
	float ActiveADSBase = ADSBaseSpreadGap;
	float ActiveADSMax = ADSMaxSpreadGap;
	if (ActiveStyle == ELSCrosshairStyle::ShotgunCircle)
	{
		ActiveHipBase = ShotgunHipfireBaseRadius;
		ActiveHipMax = ShotgunHipfireMaxRadius;
		ActiveADSBase = ShotgunADSBaseRadius;
		ActiveADSMax = ShotgunADSMaxRadius;
	}
	else if (ActiveStyle == ELSCrosshairStyle::LauncherBracket)
	{
		ActiveHipBase = LauncherHipfireBaseRadius;
		ActiveHipMax = LauncherHipfireMaxRadius;
		ActiveADSBase = LauncherADSBaseRadius;
		ActiveADSMax = LauncherADSMaxRadius;
	}

	const float BaseMin = bIsADS ? ActiveADSBase : ActiveHipBase;
	const float BaseMax = bIsADS ? ActiveADSMax : ActiveHipMax;
	float TargetGap = FMath::Lerp(BaseMin, BaseMax, FiringSpreadRatio);

	// 4. 跑路与跳跃动态外扩惩罚（速度越快扩散越大）：
	float MovementAdd = MoveRatio * HipfireMaxMovementSpreadGap;
	if (bIsInAir)
	{
		MovementAdd += InAirSpreadPenaltyGap;
	}
	if (bIsADS)
	{
		MovementAdd *= ADSMovementSpreadMultiplier;
	}
	if (bIsCrouched)
	{
		MovementAdd *= CrouchSpreadMultiplier;
	}

	TargetGap += MovementAdd;

	// 5. 极速平滑插值，兼顾起步外扩的呼吸感与停步急停的弹性回正
	CurrentSpreadGap = FMath::FInterpTo(CurrentSpreadGap, TargetGap, InDeltaTime, SpreadInterpSpeed);

	// 6. 正向四条准星线条向外平移扩散（线条自身的尺寸与粗细严格恒定不变！）
	if (Crosshair_Top)
	{
		Crosshair_Top->SetRenderTranslation(FVector2D(0.0f, -CurrentSpreadGap));
	}
	if (Crosshair_Bottom)
	{
		Crosshair_Bottom->SetRenderTranslation(FVector2D(0.0f, CurrentSpreadGap));
	}
	if (Crosshair_Left)
	{
		Crosshair_Left->SetRenderTranslation(FVector2D(-CurrentSpreadGap, 0.0f));
	}
	if (Crosshair_Right)
	{
		Crosshair_Right->SetRenderTranslation(FVector2D(CurrentSpreadGap, 0.0f));
	}

	// 7. 命中标记 HitMarker 动态更新（对角 45° 扩散，完全与准星 CurrentSpreadGap 保持同心同频）
	if (HitMarkerTimeRemaining > 0.0f)
	{
		HitMarkerTimeRemaining -= InDeltaTime;
		const float Alpha = FMath::Clamp(HitMarkerTimeRemaining / HitMarkerDuration, 0.0f, 1.0f);
		
		// 爆头金红，普中高亮白
		const FLinearColor HitColor = bLastHitWasHeadshot ? HitMarkerHeadshotColor : HitMarkerNormalColor;
		const FLinearColor FinalColor(HitColor.R, HitColor.G, HitColor.B, HitColor.A * Alpha);

		// 对角线距离：R * cos(45°) = R * 0.70710678f
		// 对霰弹等宽环准星将命中标记收紧在中心安全半径内，保证十字/圆环均可清晰反馈命中
		const float HitMarkerRadius = FMath::Min(CurrentSpreadGap, 26.0f);
		const float DiagOffset = HitMarkerRadius * 0.70710678f;

		auto UpdateHitMarkerTick = [FinalColor](UWidget* TickWidget, const FVector2D& Translation)
		{
			if (!TickWidget) return;
			if (TickWidget->GetVisibility() != ESlateVisibility::HitTestInvisible)
			{
				TickWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			TickWidget->SetRenderTranslation(Translation);
			if (UImage* Img = Cast<UImage>(TickWidget))
			{
				Img->SetColorAndOpacity(FinalColor);
			}
		};

		UpdateHitMarkerTick(HitMarker_TL, FVector2D(-DiagOffset, -DiagOffset));
		UpdateHitMarkerTick(HitMarker_TR, FVector2D(DiagOffset, -DiagOffset));
		UpdateHitMarkerTick(HitMarker_BL, FVector2D(-DiagOffset, DiagOffset));
		UpdateHitMarkerTick(HitMarker_BR, FVector2D(DiagOffset, DiagOffset));
	}
	else
	{
		// 倒计时结束，折叠 HitMarker，零渲染与布局开销
		if (HitMarker_TL && HitMarker_TL->GetVisibility() != ESlateVisibility::Collapsed) HitMarker_TL->SetVisibility(ESlateVisibility::Collapsed);
		if (HitMarker_TR && HitMarker_TR->GetVisibility() != ESlateVisibility::Collapsed) HitMarker_TR->SetVisibility(ESlateVisibility::Collapsed);
		if (HitMarker_BL && HitMarker_BL->GetVisibility() != ESlateVisibility::Collapsed) HitMarker_BL->SetVisibility(ESlateVisibility::Collapsed);
		if (HitMarker_BR && HitMarker_BR->GetVisibility() != ESlateVisibility::Collapsed) HitMarker_BR->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 彻底屏蔽旧版静态单图 HitMarker_Image，防止蓝图动画强行显示导致的割裂重影
	if (HitMarker_Image && HitMarker_Image->GetVisibility() != ESlateVisibility::Collapsed)
	{
		HitMarker_Image->SetVisibility(ESlateVisibility::Collapsed);
		HitMarker_Image->SetRenderOpacity(0.0f);
	}

	// 8. 广播蓝图事件，允许蓝图层获取精确的像素位移与开镜状态
	OnCrosshairSpreadUpdated(CurrentSpreadGap, FiringSpreadRatio, bIsADS);

	// 9. 更新所有存活的限量伤害跳字位置与渐隐
	UpdateFloatingDamagePops(InDeltaTime);

	// 10. 更新角色身侧弧形体力条、手雷预瞄高亮、波次方位 HUD 与玩家受击红晕/方位反馈
	UpdateCharacterStaminaArc(InDeltaTime);
	UpdateObjectiveTrackerHUD(InDeltaTime);
	UpdatePlayerHitFeedback(InDeltaTime);
	if (BoundThrowableComp)
	{
		const bool bAimingNow = BoundThrowableComp->IsAimingThrow();
		if (bAimingNow != bWasAimingGrenade)
		{
			UpdateGrenadeSlotDisplay(BoundThrowableComp->GetCurrentGrenadeCount(), BoundThrowableComp->GetMaxGrenadeCount(), bAimingNow);
		}
	}
}

void ULSHUDWidget::BindToWeapon(ALSWeaponBase* Weapon)
{
	if (CurrentBoundWeapon)
	{
		CurrentBoundWeapon->OnAmmoChanged.RemoveDynamic(this, &ULSHUDWidget::HandleAmmoChanged);
	}
	
	CurrentBoundWeapon = Weapon;
	
	if (CurrentBoundWeapon)
	{
		CurrentBoundWeapon->OnAmmoChanged.AddDynamic(this, &ULSHUDWidget::HandleAmmoChanged);
		OnAmmoUpdated(CurrentBoundWeapon->GetCurrentAmmo(), CurrentBoundWeapon->GetMagazineSize(), CurrentBoundWeapon->GetCurrentReserveAmmo());

		// 依据新换上的武器准星形态，自适应调整四向线条与中心点可见性（霰弹圆环与榴弹括弧由 NativePaint 绘制，隐藏四向直条）
		const ELSCrosshairStyle Style = CurrentBoundWeapon->GetCrosshairStyle();
		const bool bShowCrossLines = bEnableProceduralCrosshair && (Style == ELSCrosshairStyle::ClassicCross);
		const bool bShowDot = bEnableProceduralCrosshair && (
			(Style == ELSCrosshairStyle::DotOnly) ||
			(Style == ELSCrosshairStyle::ShotgunCircle && bShowShotgunCenterDot) ||
			(Style == ELSCrosshairStyle::LauncherBracket && bShowLauncherCenterDot) ||
			(Style == ELSCrosshairStyle::ClassicCross && bShowCenterDot));

		const ESlateVisibility LinesVis = bShowCrossLines ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		const ESlateVisibility DotVis = bShowDot ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;

		if (Crosshair_Top) Crosshair_Top->SetVisibility(LinesVis);
		if (Crosshair_Bottom) Crosshair_Bottom->SetVisibility(LinesVis);
		if (Crosshair_Left) Crosshair_Left->SetVisibility(LinesVis);
		if (Crosshair_Right) Crosshair_Right->SetVisibility(LinesVis);
		if (Crosshair_CenterDot) Crosshair_CenterDot->SetVisibility(DotVis);

		// 切枪时立即同步准星初始半径，避免从步枪切重武器时半径慢悠悠放大
		bool bIsADS = false;
		if (BoundCharacter && BoundCharacter->GetCameraComponent())
		{
			bIsADS = BoundCharacter->GetCameraComponent()->IsADS();
		}
		if (Style == ELSCrosshairStyle::ShotgunCircle)
		{
			CurrentSpreadGap = bIsADS ? ShotgunADSBaseRadius : ShotgunHipfireBaseRadius;
		}
		else if (Style == ELSCrosshairStyle::LauncherBracket)
		{
			CurrentSpreadGap = bIsADS ? LauncherADSBaseRadius : LauncherHipfireBaseRadius;
		}
		else
		{
			CurrentSpreadGap = bIsADS ? ADSBaseSpreadGap : HipfireBaseSpreadGap;
		}
	}
	
	OnWeaponSwitched(CurrentBoundWeapon);
}

void ULSHUDWidget::HandleWeaponChanged(ALSWeaponBase* NewWeapon)
{
	BindToWeapon(NewWeapon);
	UpdateWeaponSlotsDisplay();
}

void ULSHUDWidget::HandleAmmoChanged(int32 CurrentAmmo, int32 MagazineSize, int32 ReserveAmmo)
{
	OnAmmoUpdated(CurrentAmmo, MagazineSize, ReserveAmmo);
}

void ULSHUDWidget::TriggerHitMarker(bool bIsHeadshot)
{
	HitMarkerTimeRemaining = HitMarkerDuration;
	bLastHitWasHeadshot = bIsHeadshot;
	OnHitMarkerTriggered(bIsHeadshot);
}

void ULSHUDWidget::HandleDamageDealt(const FLSDamageContext& DamageContext)
{
	APawn* OwningPawn = GetOwningPlayerPawn();
	if (!OwningPawn || !DamageContext.DamageCauser)
	{
		return;
	}
	if (DamageContext.DamageCauser != OwningPawn && DamageContext.DamageCauser->GetOwner() != OwningPawn)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		if (LastHitSoundTime < 0.0 || (Now - LastHitSoundTime) >= static_cast<double>(HitSoundCooldown))
		{
			LastHitSoundTime = Now;
			USoundBase* SoundToPlay = DamageContext.bIsHeadshot ? HitHeadshotSound : HitNormalSound;
			if (SoundToPlay)
			{
				UGameplayStatics::PlaySound2D(this, SoundToPlay);
			}
		}
	}

	TriggerHitMarker(DamageContext.bIsHeadshot);
	SpawnFloatingDamagePop(DamageContext);
}

void ULSHUDWidget::HandleEnemyKilled(AActor* Victim, AActor* Killer)
{
	if (!KillConfirmSound || !Killer)
	{
		return;
	}

	APawn* OwningPawn = GetOwningPlayerPawn();
	if (!OwningPawn)
	{
		return;
	}

	// Killer 可能是玩家 Pawn 本身，也可能是武器/手雷（其 Owner 才是玩家 Pawn）
	if (Killer == OwningPawn || Killer->GetOwner() == OwningPawn)
	{
		float ComboPitch = 1.0f;
		if (const UWorld* World = GetWorld())
		{
			const double Now = World->GetTimeSeconds();
			if (LastKillTime >= 0.0 && (Now - LastKillTime) <= static_cast<double>(KillComboResetTime))
			{
				CurrentKillCombo++;
			}
			else
			{
				CurrentKillCombo = 1;
			}
			LastKillTime = Now;
			ComboPitch = FMath::Clamp(1.0f + static_cast<float>(CurrentKillCombo - 1) * KillComboPitchStep, 1.0f, MaxKillComboPitch);
		}

		UGameplayStatics::PlaySound2D(this, KillConfirmSound, 1.0f, ComboPitch);
	}
}

int32 ULSHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	int32 MaxLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);

	if (bEnableProceduralCrosshair && CurrentBoundWeapon)
	{
		const ELSCrosshairStyle Style = CurrentBoundWeapon->GetCrosshairStyle();
		const FVector2f Center = FVector2f(AllottedGeometry.GetLocalSize()) * 0.5f;

		if (Style == ELSCrosshairStyle::ShotgunCircle)
		{
			const float Radius = FMath::Max(6.0f, CurrentSpreadGap);
			const int32 Segments = FMath::Max(4, ShotgunCircleSegmentsPerArc);
			const float HalfSpanDeg = FMath::Max(5.0f, 45.0f - (ShotgunCircleArcGapDegrees * 0.5f));

			// 在 0° / 90° / 180° / 270° 四个象限绘制四段圆弧，在 45° 对角线处留白以配合 HitMarker 闪烁
			static const float QuadrantCentersDeg[4] = { 0.0f, 90.0f, 180.0f, 270.0f };
			for (int32 ArcIdx = 0; ArcIdx < 4; ++ArcIdx)
			{
				const float StartDeg = QuadrantCentersDeg[ArcIdx] - HalfSpanDeg;
				const float EndDeg = QuadrantCentersDeg[ArcIdx] + HalfSpanDeg;

				TArray<FVector2f> ArcPoints;
				ArcPoints.Reserve(Segments + 1);
				for (int32 Seg = 0; Seg <= Segments; ++Seg)
				{
					const float Alpha = static_cast<float>(Seg) / static_cast<float>(Segments);
					const float AngleRad = FMath::DegreesToRadians(FMath::Lerp(StartDeg, EndDeg, Alpha));
					ArcPoints.Emplace(Center.X + FMath::Cos(AngleRad) * Radius, Center.Y + FMath::Sin(AngleRad) * Radius);
				}

				FSlateDrawElement::MakeLines(
					OutDrawElements,
					MaxLayer + 1,
					AllottedGeometry.ToPaintGeometry(),
					MoveTemp(ArcPoints),
					ESlateDrawEffect::None,
					ShotgunCircleColor,
					true,
					ShotgunCircleThickness
				);
			}
			MaxLayer += 1;
		}
		else if (Style == ELSCrosshairStyle::LauncherBracket)
		{
			const float HalfW = FMath::Max(10.0f, CurrentSpreadGap);
			const float HalfH = LauncherBracketHalfHeight;
			const float Wing = LauncherBracketWingLength;

			auto DrawLineStrip = [&](TArray<FVector2f>&& Points)
			{
				FSlateDrawElement::MakeLines(
					OutDrawElements,
					MaxLayer + 1,
					AllottedGeometry.ToPaintGeometry(),
					MoveTemp(Points),
					ESlateDrawEffect::None,
					LauncherCrosshairColor,
					true,
					LauncherCrosshairThickness
				);
			};

			// 左右对称测距括弧 [  ·  ]
			DrawLineStrip({
				FVector2f(Center.X - HalfW + Wing, Center.Y - HalfH),
				FVector2f(Center.X - HalfW, Center.Y - HalfH),
				FVector2f(Center.X - HalfW, Center.Y + HalfH),
				FVector2f(Center.X - HalfW + Wing, Center.Y + HalfH)
			});
			DrawLineStrip({
				FVector2f(Center.X + HalfW - Wing, Center.Y - HalfH),
				FVector2f(Center.X + HalfW, Center.Y - HalfH),
				FVector2f(Center.X + HalfW, Center.Y + HalfH),
				FVector2f(Center.X + HalfW - Wing, Center.Y + HalfH)
			});

			// 抛物线弹道下坠参考刻度线
			DrawLineStrip({ FVector2f(Center.X - 6.0f, Center.Y + 12.0f), FVector2f(Center.X + 6.0f, Center.Y + 12.0f) });
			DrawLineStrip({ FVector2f(Center.X - 3.5f, Center.Y + 21.0f), FVector2f(Center.X + 3.5f, Center.Y + 21.0f) });

			MaxLayer += 1;
		}
	}

	// 角色身侧弧形体力条（屏幕空间投影，满体力自动淡出）
	if (bEnableCharacterStaminaArc && StaminaArcAlpha > 0.01f && bHasValidStaminaArcPos)
	{
		constexpr int32 ArcSegments = 20;
		auto BuildArcPoints = [this](float FillRatio) -> TArray<FVector2f>
		{
			TArray<FVector2f> Points;
			const int32 Segs = FMath::Max(2, FMath::RoundToInt(static_cast<float>(ArcSegments) * FillRatio));
			Points.Reserve(Segs + 1);
			const FVector2f ArcCenter(static_cast<float>(StaminaArcScreenPos.X), static_cast<float>(StaminaArcScreenPos.Y));
			const float Radius = FMath::Max(12.0f, StaminaArcRadius);
			const float EndDeg = StaminaArcStartDeg + (StaminaArcSweepDeg * FMath::Clamp(FillRatio, 0.0f, 1.0f));
			for (int32 i = 0; i <= Segs; ++i)
			{
				const float T = static_cast<float>(i) / static_cast<float>(Segs);
				const float Rad = FMath::DegreesToRadians(FMath::Lerp(StaminaArcStartDeg, EndDeg, T));
				Points.Emplace(ArcCenter.X + FMath::Cos(Rad) * Radius, ArcCenter.Y + FMath::Sin(Rad) * Radius);
			}
			return Points;
		};

		FLinearColor BgCol = StaminaArcBgColor;
		BgCol.A *= StaminaArcAlpha;
		FSlateDrawElement::MakeLines(
			OutDrawElements,
			MaxLayer + 1,
			AllottedGeometry.ToPaintGeometry(),
			BuildArcPoints(1.0f),
			ESlateDrawEffect::None,
			BgCol,
			true,
			StaminaArcThickness + 3.0f
		);

		if (CachedStaminaRatio > 0.01f)
		{
			FLinearColor FillCol = bStaminaExhaustedVisual ? StaminaArcExhaustedColor : StaminaArcFillColor;
			FillCol.A *= StaminaArcAlpha;
			FSlateDrawElement::MakeLines(
				OutDrawElements,
				MaxLayer + 2,
				AllottedGeometry.ToPaintGeometry(),
				BuildArcPoints(CachedStaminaRatio),
				ESlateDrawEffect::None,
				FillCol,
				true,
				StaminaArcThickness
			);
		}
		MaxLayer += 2;
	}

	MaxLayer = PaintPlayerHitFeedback(AllottedGeometry, OutDrawElements, MaxLayer);

	return MaxLayer;
}

void ULSHUDWidget::SetupExtractionHUD()
{
	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return;
	}

	if (!ExtractionTitleText)
	{
		ExtractionTitleText = NewObject<UTextBlock>(this, FName("Auto_Extraction_Title"));
		if (ExtractionTitleText)
		{
			ExtractionTitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 1.0f, 0.92f, 1.0f)));
			ExtractionTitleText->SetJustification(ETextJustify::Center);
			ExtractionTitleText->SetShadowOffset(FVector2D(1.5f, 1.5f));
			ExtractionTitleText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
			FSlateFontInfo FontInfo = ExtractionTitleText->GetFont();
			FontInfo.Size = 18;
			ExtractionTitleText->SetFont(FontInfo);
			ExtractionTitleText->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(ExtractionTitleText))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.0f, 0.5f, 0.0f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.0f));
				PanelSlot->SetPosition(FVector2D(0.0f, 52.0f));
				PanelSlot->SetAutoSize(true);
				PanelSlot->SetZOrder(10);
			}
		}
	}

	if (!ExtractionProgressBar)
	{
		ExtractionProgressBar = NewObject<UProgressBar>(this, FName("Auto_Extraction_Bar"));
		if (ExtractionProgressBar)
		{
			ExtractionProgressBar->SetFillColorAndOpacity(FLinearColor(0.18f, 0.92f, 0.68f, 1.0f));
			ExtractionProgressBar->SetPercent(0.0f);
			ExtractionProgressBar->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(ExtractionProgressBar))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.0f, 0.5f, 0.0f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.0f));
				PanelSlot->SetPosition(FVector2D(0.0f, 84.0f));
				PanelSlot->SetSize(FVector2D(340.0f, 10.0f));
				PanelSlot->SetZOrder(10);
			}
		}
	}

	if (!ExtractionPenaltyText)
	{
		ExtractionPenaltyText = NewObject<UTextBlock>(this, FName("Auto_Extraction_Penalty"));
		if (ExtractionPenaltyText)
		{
			ExtractionPenaltyText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.78f, 0.25f, 1.0f)));
			ExtractionPenaltyText->SetJustification(ETextJustify::Center);
			ExtractionPenaltyText->SetShadowOffset(FVector2D(1.5f, 1.5f));
			ExtractionPenaltyText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
			FSlateFontInfo FontInfo = ExtractionPenaltyText->GetFont();
			FontInfo.Size = 14;
			ExtractionPenaltyText->SetFont(FontInfo);
			ExtractionPenaltyText->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(ExtractionPenaltyText))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.0f, 0.5f, 0.0f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.0f));
				PanelSlot->SetPosition(FVector2D(0.0f, 102.0f));
				PanelSlot->SetAutoSize(true);
				PanelSlot->SetZOrder(10);
			}
		}
	}

	if (!ExtractionResultText)
	{
		ExtractionResultText = NewObject<UTextBlock>(this, FName("Auto_Extraction_Result"));
		if (ExtractionResultText)
		{
			ExtractionResultText->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.0f, 0.65f, 1.0f)));
			ExtractionResultText->SetJustification(ETextJustify::Center);
			ExtractionResultText->SetShadowOffset(FVector2D(2.0f, 2.0f));
			ExtractionResultText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
			FSlateFontInfo FontInfo = ExtractionResultText->GetFont();
			FontInfo.Size = 28;
			ExtractionResultText->SetFont(FontInfo);
			ExtractionResultText->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(ExtractionResultText))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.32f, 0.5f, 0.32f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
				PanelSlot->SetPosition(FVector2D::ZeroVector);
				PanelSlot->SetAutoSize(true);
				PanelSlot->SetZOrder(15);
			}
		}
	}
}

void ULSHUDWidget::UpdateExtractionProgress(const FText& PointName, float Progress, float RemainingSeconds, int32 AliveEnemyCount, float PenaltySeconds)
{
	if (!ExtractionTitleText || !ExtractionProgressBar || !ExtractionPenaltyText)
	{
		SetupExtractionHUD();
	}

	if (!PointName.IsEmpty())
	{
		CachedExtractionPointName = PointName;
	}

	const bool bHasPenalty = (AliveEnemyCount > 0 && PenaltySeconds > KINDA_SMALL_NUMBER);

	if (ExtractionTitleText)
	{
		const FString Label = CachedExtractionPointName.IsEmpty()
			? FString::Printf(TEXT("正在撤离  %.1fs"), RemainingSeconds)
			: FString::Printf(TEXT("正在撤离 [%s]  %.1fs"), *CachedExtractionPointName.ToString(), RemainingSeconds);
		ExtractionTitleText->SetText(FText::FromString(Label));
		ExtractionTitleText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (ExtractionProgressBar)
	{
		ExtractionProgressBar->SetFillColorAndOpacity(bHasPenalty
			? FLinearColor(1.0f, 0.68f, 0.18f, 1.0f)
			: FLinearColor(0.18f, 0.92f, 0.68f, 1.0f));
		ExtractionProgressBar->SetPercent(FMath::Clamp(Progress, 0.0f, 1.0f));
		ExtractionProgressBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	}

	if (ExtractionPenaltyText)
	{
		if (bHasPenalty)
		{
			ExtractionPenaltyText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.78f, 0.25f, 1.0f)));
			ExtractionPenaltyText->SetText(FText::FromString(FString::Printf(
				TEXT("⚠️ 场内存活 %d 名敌人 · 撤离延时 +%.1fs（清怪可实时缩短）"),
				AliveEnemyCount, PenaltySeconds)));
		}
		else
		{
			ExtractionPenaltyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.45f, 1.0f, 0.72f, 1.0f)));
			ExtractionPenaltyText->SetText(FText::FromString(TEXT("✅ 敌情已肃清 · 标准撤离速率")));
		}
		ExtractionPenaltyText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void ULSHUDWidget::HideExtractionProgress()
{
	if (ExtractionTitleText)
	{
		ExtractionTitleText->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ExtractionProgressBar)
	{
		ExtractionProgressBar->SetVisibility(ESlateVisibility::Collapsed);
		ExtractionProgressBar->SetPercent(0.0f);
	}
	if (ExtractionPenaltyText)
	{
		ExtractionPenaltyText->SetVisibility(ESlateVisibility::Collapsed);
	}
}

static FString FormatDurationMMSS(float TotalSeconds)
{
	const int32 ClampedSec = FMath::Max(0, FMath::RoundToInt(TotalSeconds));
	return FString::Printf(TEXT("%02d:%02d"), ClampedSec / 60, ClampedSec % 60);
}

static FString FormatDirectionalWaypoint(const FVector& ViewerLoc, float CameraYawDeg, const FVector& TargetLoc, const FString& Label, const FString& Suffix = FString())
{
	const FVector Delta = TargetLoc - ViewerLoc;
	const float DistMeters = Delta.Size2D() * 0.01f;
	const float TargetYaw = Delta.Rotation().Yaw;
	const float RelYaw = FRotator::NormalizeAxis(TargetYaw - CameraYawDeg);

	const TCHAR* Arrow = TEXT("↑");
	if (RelYaw >= -22.5f && RelYaw <= 22.5f) Arrow = TEXT("↑");
	else if (RelYaw > 22.5f && RelYaw <= 67.5f) Arrow = TEXT("↗");
	else if (RelYaw > 67.5f && RelYaw <= 112.5f) Arrow = TEXT("→");
	else if (RelYaw > 112.5f && RelYaw <= 157.5f) Arrow = TEXT("↘");
	else if (RelYaw >= -67.5f && RelYaw < -22.5f) Arrow = TEXT("↖");
	else if (RelYaw >= -112.5f && RelYaw < -67.5f) Arrow = TEXT("←");
	else if (RelYaw >= -157.5f && RelYaw < -112.5f) Arrow = TEXT("↙");
	else Arrow = TEXT("↓");

	if (!Suffix.IsEmpty())
	{
		return FString::Printf(TEXT("%s %s %.0fm %s"), *Label, Arrow, DistMeters, *Suffix);
	}
	return FString::Printf(TEXT("%s %s %.0fm"), *Label, Arrow, DistMeters);
}

void ULSHUDWidget::ShowExtractionSuccess(const FLSRaidReport& Report)
{
	HideExtractionProgress();
	SetPauseMenuVisible(false);
	if (RaidWipeOverlay)
	{
		RaidWipeOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (ExtractionResultText)
	{
		ExtractionResultText->SetVisibility(ESlateVisibility::Collapsed);
	}

	if (!ExtractionSuccessOverlay && bEnableEndGameAndPauseMenus)
	{
		SetupMenuOverlays();
	}

	const FString DurationStr = FormatDurationMMSS(Report.RaidDurationSeconds);
	const TCHAR* HazardName = TEXT("普通");
	switch (Report.HazardLevel)
	{
	case ELSHazardDifficulty::Low:     HazardName = TEXT("简单"); break;
	case ELSHazardDifficulty::Medium:  HazardName = TEXT("普通"); break;
	case ELSHazardDifficulty::Hard:    HazardName = TEXT("困难"); break;
	case ELSHazardDifficulty::Extreme: HazardName = TEXT("极难"); break;
	}

	FString Detail = FString::Printf(
		TEXT("难度: %s   |   用时: %s   |   击杀: %d"),
		HazardName, *DurationStr, Report.EnemiesKilled);
	if (Report.ExtractedItemCount > 0 || Report.TotalExtractedValue > 0.0f)
	{
		Detail += FString::Printf(TEXT("\n额外战利品: %d 件   |   估值: %.0f 金币"),
			Report.ExtractedItemCount, Report.TotalExtractedValue);
	}

	const ALSDefenseCore* ActiveCore = CachedDefenseCore.Get();
	if (!ActiveCore)
	{
		if (UWorld* World = GetWorld())
		{
			for (ALSDefenseCore* Core : TActorRange<ALSDefenseCore>(World))
			{
				if (IsValid(Core))
				{
					ActiveCore = Core;
					break;
				}
			}
		}
	}

	const bool bIsDefenseVictory = (ActiveCore != nullptr);
	if (ActiveCore)
	{
		const int32 CorePct = FMath::RoundToInt(ActiveCore->GetHealthRatio() * 100.0f);
		Detail += FString::Printf(TEXT("   |   核心剩余: %d%%"), CorePct);
	}

	if (ExtractionSuccessOverlay)
	{
		if (UBorder* Card = Cast<UBorder>(ExtractionSuccessOverlay->GetContent()))
		{
			if (UVerticalBox* VBox = Cast<UVerticalBox>(Card->GetContent()))
			{
				if (UTextBlock* TitleBlock = Cast<UTextBlock>(VBox->GetChildAt(0)))
				{
					TitleBlock->SetText(FText::FromString(
						bIsDefenseVictory ? TEXT("防守成功 · VICTORY") : TEXT("撤离成功 · VICTORY")));
				}
			}
		}
		if (ExtractionSuccessDetailText)
		{
			ExtractionSuccessDetailText->SetText(FText::FromString(Detail));
		}
		ExtractionSuccessOverlay->SetVisibility(ESlateVisibility::Visible);
		return;
	}

	if (!ExtractionResultText)
	{
		SetupExtractionHUD();
	}

	if (ExtractionResultText)
	{
		const FString Msg = FString::Printf(TEXT("%s\n%s"),
			bIsDefenseVictory ? TEXT("防守成功 · VICTORY") : TEXT("撤离成功 · VICTORY"),
			*Detail);
		ExtractionResultText->SetText(FText::FromString(Msg));
		ExtractionResultText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void ULSHUDWidget::SetupInteractHUD()
{
	if (!bEnableAutoInteractHUD)
	{
		return;
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return;
	}

	if (!InteractPromptText)
	{
		InteractPromptText = NewObject<UTextBlock>(this, FName("Auto_Interact_Prompt"));
		if (InteractPromptText)
		{
			InteractPromptText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f)));
			InteractPromptText->SetJustification(ETextJustify::Center);
			InteractPromptText->SetShadowOffset(FVector2D(1.5f, 1.5f));
			InteractPromptText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
			FSlateFontInfo FontInfo = InteractPromptText->GetFont();
			FontInfo.Size = 18;
			InteractPromptText->SetFont(FontInfo);
			InteractPromptText->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(InteractPromptText))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.62f, 0.5f, 0.62f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
				PanelSlot->SetPosition(FVector2D::ZeroVector);
				PanelSlot->SetAutoSize(true);
				PanelSlot->SetZOrder(12);
			}
		}
	}

	if (!InteractProgressBar)
	{
		InteractProgressBar = NewObject<UProgressBar>(this, FName("Auto_Interact_Bar"));
		if (InteractProgressBar)
		{
			InteractProgressBar->SetFillColorAndOpacity(FLinearColor(0.25f, 0.85f, 1.0f, 1.0f));
			InteractProgressBar->SetPercent(0.0f);
			InteractProgressBar->SetVisibility(ESlateVisibility::Collapsed);

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(InteractProgressBar))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 0.66f, 0.5f, 0.66f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
				PanelSlot->SetPosition(FVector2D::ZeroVector);
				PanelSlot->SetSize(FVector2D(220.0f, 8.0f));
				PanelSlot->SetZOrder(12);
			}
		}
	}
}

void ULSHUDWidget::UpdateInteractPrompt(bool bIsVisible, const FText& PromptText)
{
	if (bEnableAutoInteractHUD)
	{
		if (!InteractPromptText)
		{
			SetupInteractHUD();
		}

		if (InteractPromptText)
		{
			if (bIsVisible && !PromptText.IsEmpty())
			{
				InteractPromptText->SetText(PromptText);
				InteractPromptText->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
			else
			{
				InteractPromptText->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	OnInteractPromptUpdated(bIsVisible, PromptText);
}

void ULSHUDWidget::UpdateInteractProgress(float ProgressRatio)
{
	const float ClampedRatio = FMath::Clamp(ProgressRatio, 0.0f, 1.0f);
	if (bEnableAutoInteractHUD)
	{
		if (!InteractProgressBar)
		{
			SetupInteractHUD();
		}

		if (InteractProgressBar)
		{
			InteractProgressBar->SetPercent(ClampedRatio);
			InteractProgressBar->SetVisibility(ClampedRatio > KINDA_SMALL_NUMBER ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		}
	}

	OnInteractProgressUpdated(ClampedRatio);
}

float ULSHUDWidget::GetCurrentSpreadRatio() const
{
	return CurrentBoundWeapon ? CurrentBoundWeapon->GetSpreadRatio() : 0.0f;
}

void ULSHUDWidget::BindToCharacter(ALSCharacterBase* NewCharacter)
{
    if (NewCharacter == BoundCharacter && BoundCharacter != nullptr) return;

    // 1. 直连解绑旧组件的委托
    if (CachedWeaponComp)
    {
        CachedWeaponComp->OnWeaponChanged.RemoveDynamic(this, &ULSHUDWidget::HandleWeaponChanged);
    }
    if (BoundHealthComp)
    {
        BoundHealthComp->OnHealthChanged.RemoveDynamic(this, &ULSHUDWidget::HandleHealthChanged);
        BoundHealthComp->OnLowHealth.RemoveDynamic(this, &ULSHUDWidget::HandleLowHealth);
    }
    if (BoundStaminaComp)
    {
        BoundStaminaComp->OnStaminaChanged.RemoveDynamic(this, &ULSHUDWidget::HandleStaminaChanged);
        BoundStaminaComp->OnStaminaExhausted.RemoveDynamic(this, &ULSHUDWidget::HandleStaminaExhausted);
    }
    if (BoundThrowableComp)
    {
        BoundThrowableComp->OnGrenadeCountChanged.RemoveDynamic(this, &ULSHUDWidget::HandleGrenadeCountChanged);
    }
    if (BoundEnergyComp)
    {
        BoundEnergyComp->OnEnergyChanged.RemoveDynamic(this, &ULSHUDWidget::HandleEnergyChanged);
    }
    if (BoundSkillComp)
    {
        BoundSkillComp->OnSkillCooldownChanged.RemoveDynamic(this, &ULSHUDWidget::HandleSkillCooldownChanged);
    }
    if (BoundCharacter)
    {
        BoundCharacter->OnCharacterHitFeedback.RemoveDynamic(this, &ULSHUDWidget::HandlePlayerHitFeedback);
    }

    BoundCharacter = NewCharacter;
    if (!BoundCharacter) return;

    BoundCharacter->OnCharacterHitFeedback.AddDynamic(this, &ULSHUDWidget::HandlePlayerHitFeedback);

    // 重新绑定武器组件与双武器槽位
    CachedWeaponComp = BoundCharacter->GetWeaponComponent();
    if (CachedWeaponComp)
    {
        CachedWeaponComp->OnWeaponChanged.AddDynamic(this, &ULSHUDWidget::HandleWeaponChanged);
        BindToWeapon(CachedWeaponComp->GetCurrentWeapon());
        RefreshWeaponSlots();
    }

    // 2. 直连绑定新角色的资源组件，并立即主动推流初始值！
    BoundHealthComp = BoundCharacter->GetHealthComponent();
    if (BoundHealthComp)
    {
        BoundHealthComp->OnHealthChanged.AddDynamic(this, &ULSHUDWidget::HandleHealthChanged);
        BoundHealthComp->OnLowHealth.AddDynamic(this, &ULSHUDWidget::HandleLowHealth);

        UpdatePlayerHealthBarDisplay(BoundHealthComp->GetCurrentHealth(), BoundHealthComp->GetMaxHealth());
        OnHealthUpdated(BoundHealthComp->GetCurrentHealth(), BoundHealthComp->GetMaxHealth());
        OnLowHealthWarning(BoundHealthComp->GetHealthPercent() <= 0.2f);
    }

    BoundStaminaComp = BoundCharacter->GetStaminaComponent();
    if (BoundStaminaComp)
    {
        BoundStaminaComp->OnStaminaChanged.AddDynamic(this, &ULSHUDWidget::HandleStaminaChanged);
        BoundStaminaComp->OnStaminaExhausted.AddDynamic(this, &ULSHUDWidget::HandleStaminaExhausted);
        CachedStaminaRatio = BoundStaminaComp->GetStaminaRatio();
        OnStaminaUpdated(BoundStaminaComp->GetCurrentStamina(), BoundStaminaComp->GetMaxStamina(), CachedStaminaRatio);
    }

    BoundThrowableComp = BoundCharacter->GetThrowableComponent();
    if (BoundThrowableComp)
    {
        BoundThrowableComp->OnGrenadeCountChanged.AddDynamic(this, &ULSHUDWidget::HandleGrenadeCountChanged);
        UpdateGrenadeSlotDisplay(BoundThrowableComp->GetCurrentGrenadeCount(), BoundThrowableComp->GetMaxGrenadeCount(), BoundThrowableComp->IsAimingThrow());
    }

    BoundEnergyComp = BoundCharacter->GetEnergyComponent();
    if (BoundEnergyComp)
    {
        BoundEnergyComp->OnEnergyChanged.AddDynamic(this, &ULSHUDWidget::HandleEnergyChanged);
        OnBurstEnergyUpdated(BoundEnergyComp->GetCurrentEnergy(), BoundEnergyComp->GetMaxEnergy(), BoundEnergyComp->GetEnergyRatio());
    }

    BoundSkillComp = BoundCharacter->GetSkillComponent();
    if (BoundSkillComp)
    {
        BoundSkillComp->OnSkillCooldownChanged.AddDynamic(this, &ULSHUDWidget::HandleSkillCooldownChanged);
        OnSkillCooldownUpdated(BoundSkillComp->GetSkillCooldownRemaining(), 
                               BoundSkillComp->GetSkillCooldownRemaining(), 
                               BoundSkillComp->GetSkillCooldownRatio());
    }
}

void ULSHUDWidget::HandleHealthChanged(float CurrentHealth, float MaxHealth, bool bIsDamage)
{
    const float PreviousHealth = CachedPlayerHealth;
    UpdatePlayerHealthBarDisplay(CurrentHealth, MaxHealth);
    OnHealthUpdated(CurrentHealth, MaxHealth);
    if (MaxHealth > 0.0f && (CurrentHealth / MaxHealth) > 0.2f)
    {
        OnLowHealthWarning(false);
    }

    // 兜底：仅当确实发生较明显实际掉血（过滤上限微小下调）且未刚被主受击通道触发过时，才补触发屏幕红闪与模型闪白
    const float ActualLoss = PreviousHealth - CurrentHealth;
    if (bIsDamage && ActualLoss >= 1.0f && TimeSinceLastPlayerHitFeedback >= 0.45f)
    {
        TriggerPlayerHitFeedback(FVector::ZeroVector, false, false, 0.40f);
        if (BoundCharacter)
        {
            BoundCharacter->TriggerLocalHitFlash(false);
        }
    }
}

void ULSHUDWidget::HandleLowHealth(float CurrentHealth, float MaxHealth)
{
    OnLowHealthWarning(true);
}

void ULSHUDWidget::HandleStaminaChanged(float CurrentStamina, float MaxStamina)
{
    const float Ratio = (MaxStamina > 0.0f) ? FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f) : 0.0f;
    CachedStaminaRatio = Ratio;
    if (Ratio >= 0.15f)
    {
        bStaminaExhaustedVisual = false;
    }
    if (Ratio < 0.999f)
    {
        StaminaFullHoldTimer = StaminaArcFadeOutDelay;
    }
    OnStaminaUpdated(CurrentStamina, MaxStamina, Ratio);
}

void ULSHUDWidget::HandleStaminaExhausted()
{
    bStaminaExhaustedVisual = true;
    StaminaFullHoldTimer = StaminaArcFadeOutDelay;
}

void ULSHUDWidget::HandleGrenadeCountChanged(int32 CurrentCount, int32 MaxCount)
{
    const bool bAimingNow = BoundThrowableComp ? BoundThrowableComp->IsAimingThrow() : false;
    UpdateGrenadeSlotDisplay(CurrentCount, MaxCount, bAimingNow);
}

void ULSHUDWidget::HandleSkillCooldownChanged(float CurrentCooldown, float MaxCooldown)
{
    const float Ratio = (MaxCooldown > 0.0f) ? (CurrentCooldown / MaxCooldown) : 0.0f;
    OnSkillCooldownUpdated(CurrentCooldown, MaxCooldown, Ratio);
}

void ULSHUDWidget::HandleEnergyChanged(float CurrentEnergy, float MaxEnergy)
{
    const float Ratio = (MaxEnergy > 0.0f) ? (CurrentEnergy / MaxEnergy) : 0.0f;
    OnBurstEnergyUpdated(CurrentEnergy, MaxEnergy, Ratio);
}

void ULSHUDWidget::HandleGlobalRaidWiped()
{
	NotifyRaidWiped();
}

void ULSHUDWidget::NotifyRaidWiped()
{
	if (bHasNotifiedRaidWiped)
	{
		return;
	}
	bHasNotifiedRaidWiped = true;
	HideExtractionProgress();
	SetPauseMenuVisible(false);
	if (ExtractionSuccessOverlay)
	{
		ExtractionSuccessOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!RaidWipeOverlay && bEnableEndGameAndPauseMenus)
	{
		SetupMenuOverlays();
	}
	if (RaidWipeDetailText)
	{
		if (const ALSGameState* GS = GetWorld() ? GetWorld()->GetGameState<ALSGameState>() : nullptr)
		{
			const FString DurationStr = FormatDurationMMSS(GS->GetElapsedRaidSeconds());
			RaidWipeDetailText->SetText(FText::FromString(FString::Printf(
				TEXT("本轮防守失败\n用时: %s   |   击杀: %d"),
				*DurationStr, GS->GetTotalEnemiesKilled())));
		}
	}
	if (RaidWipeOverlay)
	{
		RaidWipeOverlay->SetVisibility(ESlateVisibility::Visible);
	}
	OnRaidWipedTriggered();
}

void ULSHUDWidget::SpawnFloatingDamagePop(const FLSDamageContext& DamageContext)
{
	if (!bEnableFloatingDamagePop || DamageContext.FinalDamage <= 0.0f)
	{
		return;
	}

	FVector HitWorldLoc = FVector::ZeroVector;
	if (!DamageContext.HitResult.ImpactPoint.IsNearlyZero())
	{
		HitWorldLoc = DamageContext.HitResult.ImpactPoint;
	}
	else if (!DamageContext.HitResult.Location.IsNearlyZero())
	{
		HitWorldLoc = DamageContext.HitResult.Location;
	}
	else if (DamageContext.TargetActor)
	{
		HitWorldLoc = DamageContext.TargetActor->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
	}
	else
	{
		return;
	}

	const float JitterXY = FMath::Max(0.0f, DamagePopJitterRadius.X);
	const float JitterZ = FMath::Max(0.0f, DamagePopJitterRadius.Y);
	HitWorldLoc += FVector(
		FMath::FRandRange(-JitterXY, JitterXY),
		FMath::FRandRange(-JitterXY, JitterXY),
		16.0f + FMath::FRandRange(0.0f, JitterZ)
	);

	// 严格维持同屏数量上限：超出时按生成顺序淘汰最早一条（队列头部 index 0）
	const int32 MaxCount = FMath::Max(1, MaxDamagePopCount);
	while (ActiveDamagePops.Num() >= MaxCount)
	{
		RecycleDamagePopEntry(ActiveDamagePops[0]);
		ActiveDamagePops.RemoveAt(0);
	}

	UTextBlock* TextWidget = AcquireDamagePopTextBlock();
	if (!TextWidget)
	{
		return;
	}

	const bool bIsReaction = DamageContext.bIsReactionDamage;
	const bool bIsCrit = DamageContext.bIsHeadshot || DamageContext.bIsCritical || bIsReaction;
	const int32 RoundedDamage = FMath::Max(1, FMath::RoundToInt(DamageContext.FinalDamage));

	FString PopText;
	if (bIsReaction)
	{
		FString ReactionLabel;
		if (const FText* FoundLabel = ReactionDisplayNames.Find(DamageContext.ReactionTag))
		{
			ReactionLabel = FoundLabel->ToString();
		}
		else if (DamageContext.ReactionTag.IsValid())
		{
			DamageContext.ReactionTag.ToString().Split(TEXT("."), nullptr, &ReactionLabel, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		}
		PopText = ReactionLabel.IsEmpty()
			? FString::Printf(TEXT("%d!"), RoundedDamage)
			: FString::Printf(TEXT("%s %d!"), *ReactionLabel, RoundedDamage);
	}
	else
	{
		PopText = bIsCrit
			? FString::Printf(TEXT("%d!"), RoundedDamage)
			: FString::Printf(TEXT("%d"), RoundedDamage);
	}

	FSlateFontInfo FontInfo = TextWidget->GetFont();
	FontInfo.Size = bIsReaction ? (DamagePopCritFontSize + 2) : (bIsCrit ? DamagePopCritFontSize : DamagePopNormalFontSize);
	TextWidget->SetFont(FontInfo);
	TextWidget->SetText(FText::FromString(PopText));

	FLinearColor BaseColor = bIsCrit ? DamagePopCritColor : DamagePopNormalColor;
	if (bIsReaction)
	{
		BaseColor = DamagePopReactionColor;
	}
	else if (bTintDamagePopByElement && DamageContext.ElementTag.IsValid())
	{
		if (const FLinearColor* FoundElemColor = ElementDamagePopColors.Find(DamageContext.ElementTag))
		{
			BaseColor = *FoundElemColor;
		}
	}
	TextWidget->SetColorAndOpacity(FSlateColor(BaseColor));

	FLSHUDDamagePopEntry NewEntry;
	NewEntry.TextWidget = TextWidget;
	NewEntry.WorldLocation = HitWorldLoc;
	NewEntry.BaseColor = BaseColor;
	NewEntry.TotalLifeTime = FMath::Max(0.15f, DamagePopLifeTime);
	NewEntry.RemainingTime = NewEntry.TotalLifeTime;

	// 生成当帧立即投影定位，防止控件在新一帧前先在左上角 (0, 0) 闪烁一帧
	UpdateDamagePopScreenTransform(NewEntry, 1.0f);
	ActiveDamagePops.Add(MoveTemp(NewEntry));
}

void ULSHUDWidget::UpdateFloatingDamagePops(float DeltaTime)
{
	if (ActiveDamagePops.IsEmpty())
	{
		return;
	}

	for (int32 Index = ActiveDamagePops.Num() - 1; Index >= 0; --Index)
	{
		FLSHUDDamagePopEntry& Entry = ActiveDamagePops[Index];
		Entry.RemainingTime -= DeltaTime;
		if (Entry.RemainingTime <= 0.0f)
		{
			RecycleDamagePopEntry(Entry);
			ActiveDamagePops.RemoveAt(Index);
			continue;
		}

		Entry.WorldLocation.Z += DamagePopFloatSpeed * DeltaTime;
		const float NormalizedRemaining = Entry.RemainingTime / FMath::Max(0.01f, Entry.TotalLifeTime);
		// 前 65% 存活时间保持满不透明便于读数，最后 35% 平滑淡出
		const float Alpha = NormalizedRemaining < 0.35f ? (NormalizedRemaining / 0.35f) : 1.0f;
		UpdateDamagePopScreenTransform(Entry, Alpha);
	}
}

bool ULSHUDWidget::UpdateDamagePopScreenTransform(const FLSHUDDamagePopEntry& Entry, float Alpha) const
{
	if (!Entry.TextWidget)
	{
		return false;
	}

	APlayerController* OwningPC = GetOwningPlayer();
	if (!OwningPC)
	{
		Entry.TextWidget->SetVisibility(ESlateVisibility::Collapsed);
		return false;
	}

	FVector2D ScreenPos = FVector2D::ZeroVector;
	const bool bOnScreen = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(OwningPC, Entry.WorldLocation, ScreenPos, true);
	if (!bOnScreen)
	{
		Entry.TextWidget->SetVisibility(ESlateVisibility::Collapsed);
		return false;
	}

	if (UCanvasPanelSlot* PanelSlot = Cast<UCanvasPanelSlot>(Entry.TextWidget->Slot))
	{
		PanelSlot->SetPosition(ScreenPos);
	}

	Entry.TextWidget->SetRenderOpacity(FMath::Clamp(Alpha, 0.0f, 1.0f));
	if (Entry.TextWidget->GetVisibility() != ESlateVisibility::HitTestInvisible)
	{
		Entry.TextWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	return true;
}

UTextBlock* ULSHUDWidget::AcquireDamagePopTextBlock()
{
	while (!DamagePopWidgetPool.IsEmpty())
	{
		UTextBlock* Pooled = DamagePopWidgetPool.Pop();
		if (Pooled)
		{
			return Pooled;
		}
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return nullptr;
	}

	UTextBlock* NewText = NewObject<UTextBlock>(this);
	if (!NewText)
	{
		return nullptr;
	}

	NewText->SetJustification(ETextJustify::Center);
	NewText->SetShadowOffset(FVector2D(1.5f, 1.5f));
	NewText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	NewText->SetVisibility(ESlateVisibility::Collapsed);

	if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(NewText))
	{
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetZOrder(25);
	}

	return NewText;
}

void ULSHUDWidget::RecycleDamagePopEntry(const FLSHUDDamagePopEntry& Entry)
{
	if (Entry.TextWidget)
	{
		Entry.TextWidget->SetVisibility(ESlateVisibility::Collapsed);
		Entry.TextWidget->SetRenderOpacity(0.0f);
		DamagePopWidgetPool.Add(Entry.TextWidget);
	}
}

FReply ULSHUDWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (IsSettingsPanelOpen() && !InKeyEvent.IsRepeat() && InKeyEvent.GetKey() == EKeys::Escape)
	{
		SetSettingsPanelVisible(false);
		return FReply::Handled();
	}

	if (bIsPauseMenuVisible && !InKeyEvent.IsRepeat()
		&& (InKeyEvent.GetKey() == EKeys::Escape || InKeyEvent.GetKey() == EKeys::P))
	{
		if (ALSPlayerController* PC = GetOwningPlayer<ALSPlayerController>())
		{
			PC->TogglePauseMenu();
		}
		return FReply::Handled();
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void ULSHUDWidget::SetupCombatHUD()
{
	if (!bEnableProceduralCombatHUD)
	{
		return;
	}

	// 自动折叠 WBP_LSUHD 中旧版零散控件，防止与统一样式的底部血条和右下角双武器栏重叠
	if (Bar_Health)
	{
		Bar_Health->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (Txt_Ammo)
	{
		Txt_Ammo->SetVisibility(ESlateVisibility::Collapsed);
	}

	// 默认为步枪槽位预填项目枪械轮廓图标（仅当未在蓝图手动覆盖时）
	if (!WeaponTypeIcons.Contains(LSTags::TAG_Weapon_Type_Rifle))
	{
		if (UTexture2D* RifleTex = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/T_Icon_Gun_Rifle_Template.T_Icon_Gun_Rifle_Template")))
		{
			WeaponTypeIcons.Add(LSTags::TAG_Weapon_Type_Rifle, RifleTex);
		}
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return;
	}

	// 1. 底部居中玩家生命条（数值 + 进度条 + 低血量红闪）
	if (!PlayerHealthContainer)
	{
		PlayerHealthContainer = NewObject<UBorder>(this, FName("Auto_Health_Container"));
		if (PlayerHealthContainer)
		{
			PlayerHealthContainer->SetBrush(FSlateColorBrush(FLinearColor::White));
			PlayerHealthContainer->SetBrushColor(FLinearColor(0.04f, 0.06f, 0.09f, 0.80f));
			PlayerHealthContainer->SetPadding(FMargin(14.0f, 8.0f));
			PlayerHealthContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

			UVerticalBox* VBox = NewObject<UVerticalBox>(this);
			if (VBox)
			{
				UHorizontalBox* HeaderRow = NewObject<UHorizontalBox>(this);
				if (HeaderRow)
				{
					UTextBlock* LabelText = NewObject<UTextBlock>(this);
					if (LabelText)
					{
						LabelText->SetText(FText::FromString(TEXT("HP · 生命值")));
						LabelText->SetColorAndOpacity(FSlateColor(FLinearColor(0.76f, 0.84f, 0.92f, 0.95f)));
						FSlateFontInfo FontInfo = LabelText->GetFont();
						FontInfo.Size = 12;
						LabelText->SetFont(FontInfo);
						if (UHorizontalBoxSlot* SlotL = HeaderRow->AddChildToHorizontalBox(LabelText))
						{
							SlotL->SetVerticalAlignment(VAlign_Center);
						}
					}

					USpacer* MidSpacer = NewObject<USpacer>(this);
					if (MidSpacer)
					{
						if (UHorizontalBoxSlot* SlotS = HeaderRow->AddChildToHorizontalBox(MidSpacer))
						{
							SlotS->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
						}
					}

					PlayerHealthValueText = NewObject<UTextBlock>(this, FName("Auto_Health_ValueText"));
					if (PlayerHealthValueText)
					{
						PlayerHealthValueText->SetText(FText::FromString(TEXT("1000 / 1000")));
						PlayerHealthValueText->SetColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f)));
						PlayerHealthValueText->SetShadowOffset(FVector2D(1.0f, 1.0f));
						PlayerHealthValueText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
						FSlateFontInfo FontInfo = PlayerHealthValueText->GetFont();
						FontInfo.Size = 14;
						PlayerHealthValueText->SetFont(FontInfo);
						if (UHorizontalBoxSlot* SlotR = HeaderRow->AddChildToHorizontalBox(PlayerHealthValueText))
						{
							SlotR->SetVerticalAlignment(VAlign_Center);
						}
					}

					if (UVerticalBoxSlot* HeaderSlot = VBox->AddChildToVerticalBox(HeaderRow))
					{
						HeaderSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 5.0f));
					}
				}

				USizeBox* BarSizeBox = NewObject<USizeBox>(this);
				if (BarSizeBox)
				{
					BarSizeBox->SetWidthOverride(360.0f);
					BarSizeBox->SetHeightOverride(11.0f);

					UBorder* BarFrame = NewObject<UBorder>(this);
					if (BarFrame)
					{
						BarFrame->SetBrush(FSlateColorBrush(FLinearColor::White));
						BarFrame->SetBrushColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.95f));
						BarFrame->SetPadding(FMargin(1.0f));

						PlayerHealthBar = NewObject<UProgressBar>(this, FName("Auto_Player_HealthBar"));
						if (PlayerHealthBar)
						{
							FProgressBarStyle BarStyle = FProgressBarStyle::GetDefault();
							BarStyle.SetBackgroundImage(FSlateColorBrush(FLinearColor(0.10f, 0.12f, 0.16f, 0.92f)));
							BarStyle.SetFillImage(FSlateColorBrush(FLinearColor::White));
							BarStyle.EnableFillAnimation = false;
							PlayerHealthBar->SetWidgetStyle(BarStyle);
							PlayerHealthBar->SetPercent(1.0f);
							PlayerHealthBar->SetFillColorAndOpacity(HealthBarNormalColor);
							BarFrame->SetContent(PlayerHealthBar);
						}
						BarSizeBox->SetContent(BarFrame);
					}
					VBox->AddChildToVerticalBox(BarSizeBox);
				}

				PlayerHealthContainer->SetContent(VBox);
			}

			if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(PlayerHealthContainer))
			{
				PanelSlot->SetAnchors(FAnchors(0.5f, 1.0f, 0.5f, 1.0f));
				PanelSlot->SetAlignment(FVector2D(0.5f, 1.0f));
				PanelSlot->SetPosition(FVector2D(0.0f, -26.0f));
				PanelSlot->SetAutoSize(true);
				PanelSlot->SetZOrder(8);
			}
		}
	}

	// 2. 右下角双武器槽位栏（1 号位冰枪 + 2 号位火榴弹 + 元素色标 + 弹药）
	if (!WeaponRackContainer)
	{
		WeaponRackContainer = NewObject<UVerticalBox>(this, FName("Auto_Weapon_Rack"));
		if (WeaponRackContainer)
		{
			WeaponRackContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

			for (int32 SlotIdx = 0; SlotIdx < 2; ++SlotIdx)
			{
				FLSHUDWeaponSlotWidgets& Card = WeaponSlotCards[SlotIdx];

				USizeBox* CardSize = NewObject<USizeBox>(this);
				CardSize->SetMinDesiredWidth(310.0f);

				Card.CardBorder = NewObject<UBorder>(this);
				Card.CardBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
				Card.CardBorder->SetBrushColor(FLinearColor(0.04f, 0.06f, 0.09f, 0.78f));
				Card.CardBorder->SetPadding(FMargin(0.0f, 6.0f, 12.0f, 6.0f));

				UHorizontalBox* Row = NewObject<UHorizontalBox>(this);

				// 左侧元素高亮竖条
				USizeBox* StripSize = NewObject<USizeBox>(this);
				StripSize->SetWidthOverride(4.0f);
				StripSize->SetHeightOverride(42.0f);
				Card.AccentStrip = NewObject<UBorder>(this);
				Card.AccentStrip->SetBrush(FSlateColorBrush(FLinearColor::White));
				Card.AccentStrip->SetBrushColor(FLinearColor(0.4f, 0.85f, 1.0f, 1.0f));
				StripSize->SetContent(Card.AccentStrip);
				if (UHorizontalBoxSlot* SSlot = Row->AddChildToHorizontalBox(StripSize))
				{
					SSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
					SSlot->SetVerticalAlignment(VAlign_Center);
				}

				// 键位序号 [1] / [2]
				Card.SlotIndexText = NewObject<UTextBlock>(this);
				Card.SlotIndexText->SetText(FText::FromString(FString::Printf(TEXT("%d"), SlotIdx + 1)));
				Card.SlotIndexText->SetColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.90f, 0.96f, 0.95f)));
				FSlateFontInfo KeyFont = Card.SlotIndexText->GetFont();
				KeyFont.Size = 15;
				Card.SlotIndexText->SetFont(KeyFont);
				if (UHorizontalBoxSlot* KSlot = Row->AddChildToHorizontalBox(Card.SlotIndexText))
				{
					KSlot->SetPadding(FMargin(2.0f, 0.0f, 10.0f, 0.0f));
					KSlot->SetVerticalAlignment(VAlign_Center);
				}

				// 武器轮廓图标或紧凑类型徽章容器
				USizeBox* IconBox = NewObject<USizeBox>(this);
				IconBox->SetWidthOverride(56.0f);
				IconBox->SetHeightOverride(28.0f);
				UOverlay* IconOverlay = NewObject<UOverlay>(this);

				Card.WeaponIconImage = NewObject<UImage>(this);
				Card.WeaponIconImage->SetDesiredSizeOverride(FVector2D(56.0f, 28.0f));
				Card.WeaponIconImage->SetVisibility(ESlateVisibility::Collapsed);
				if (UOverlaySlot* OSlot = IconOverlay->AddChildToOverlay(Card.WeaponIconImage))
				{
					OSlot->SetHorizontalAlignment(HAlign_Center);
					OSlot->SetVerticalAlignment(VAlign_Center);
				}

				Card.FallbackEmblemBorder = NewObject<UBorder>(this);
				Card.FallbackEmblemBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
				Card.FallbackEmblemBorder->SetBrushColor(FLinearColor(0.14f, 0.16f, 0.22f, 0.92f));
				Card.FallbackEmblemBorder->SetPadding(FMargin(6.0f, 2.0f));
				Card.FallbackEmblemBorder->SetHorizontalAlignment(HAlign_Center);
				Card.FallbackEmblemBorder->SetVerticalAlignment(VAlign_Center);
				Card.FallbackEmblemText = NewObject<UTextBlock>(this);
				Card.FallbackEmblemText->SetText(FText::FromString(TEXT("武器")));
				Card.FallbackEmblemText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
				FSlateFontInfo EmblemFont = Card.FallbackEmblemText->GetFont();
				EmblemFont.Size = 11;
				Card.FallbackEmblemText->SetFont(EmblemFont);
				Card.FallbackEmblemBorder->SetContent(Card.FallbackEmblemText);
				if (UOverlaySlot* FSlot = IconOverlay->AddChildToOverlay(Card.FallbackEmblemBorder))
				{
					FSlot->SetHorizontalAlignment(HAlign_Center);
					FSlot->SetVerticalAlignment(VAlign_Center);
				}

				IconBox->SetContent(IconOverlay);
				if (UHorizontalBoxSlot* ISlot = Row->AddChildToHorizontalBox(IconBox))
				{
					ISlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
					ISlot->SetVerticalAlignment(VAlign_Center);
				}

				// 中间列：武器名称 + 元素角标
				UVerticalBox* InfoCol = NewObject<UVerticalBox>(this);

				Card.WeaponNameText = NewObject<UTextBlock>(this);
				Card.WeaponNameText->SetText(FText::FromString(TEXT("未装备")));
				Card.WeaponNameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.97f, 1.0f, 1.0f)));
				FSlateFontInfo NameFont = Card.WeaponNameText->GetFont();
				NameFont.Size = 13;
				Card.WeaponNameText->SetFont(NameFont);
				if (UVerticalBoxSlot* NSlot = InfoCol->AddChildToVerticalBox(Card.WeaponNameText))
				{
					NSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 3.0f));
				}

				UHorizontalBox* BadgeRow = NewObject<UHorizontalBox>(this);
				Card.ElementBadgeBorder = NewObject<UBorder>(this);
				Card.ElementBadgeBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
				Card.ElementBadgeBorder->SetBrushColor(FLinearColor(0.10f, 0.14f, 0.20f, 0.92f));
				Card.ElementBadgeBorder->SetPadding(FMargin(6.0f, 1.0f));

				UHorizontalBox* BadgeContent = NewObject<UHorizontalBox>(this);
				Card.ElementBadgeIcon = NewObject<UImage>(this);
				Card.ElementBadgeIcon->SetDesiredSizeOverride(FVector2D(14.0f, 14.0f));
				Card.ElementBadgeIcon->SetVisibility(ESlateVisibility::Collapsed);
				BadgeContent->AddChildToHorizontalBox(Card.ElementBadgeIcon);

				Card.ElementBadgeText = NewObject<UTextBlock>(this);
				Card.ElementBadgeText->SetText(FText::FromString(TEXT("物理")));
				Card.ElementBadgeText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
				FSlateFontInfo ElemFont = Card.ElementBadgeText->GetFont();
				ElemFont.Size = 11;
				Card.ElementBadgeText->SetFont(ElemFont);
				BadgeContent->AddChildToHorizontalBox(Card.ElementBadgeText);

				Card.ElementBadgeBorder->SetContent(BadgeContent);
				BadgeRow->AddChildToHorizontalBox(Card.ElementBadgeBorder);
				InfoCol->AddChildToVerticalBox(BadgeRow);

				if (UHorizontalBoxSlot* InfoSlot = Row->AddChildToHorizontalBox(InfoCol))
				{
					InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					InfoSlot->SetVerticalAlignment(VAlign_Center);
					InfoSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
				}

				// 右侧弹药显示 (当前弹匣 / 备弹)
				Card.AmmoText = NewObject<UTextBlock>(this);
				Card.AmmoText->SetText(FText::FromString(TEXT("-- / --")));
				Card.AmmoText->SetJustification(ETextJustify::Right);
				Card.AmmoText->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.99f, 1.0f, 1.0f)));
				Card.AmmoText->SetShadowOffset(FVector2D(1.0f, 1.0f));
				Card.AmmoText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
				FSlateFontInfo AmmoFont = Card.AmmoText->GetFont();
				AmmoFont.Size = 17;
				Card.AmmoText->SetFont(AmmoFont);
				if (UHorizontalBoxSlot* ASlot = Row->AddChildToHorizontalBox(Card.AmmoText))
				{
					ASlot->SetVerticalAlignment(VAlign_Center);
					ASlot->SetHorizontalAlignment(HAlign_Right);
				}

				Card.CardBorder->SetContent(Row);
				CardSize->SetContent(Card.CardBorder);

				if (UVerticalBoxSlot* CardVSlot = WeaponRackContainer->AddChildToVerticalBox(CardSize))
				{
					CardVSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			// [E] 风涡聚怪手雷战术道具卡
			{
				USizeBox* GrenadeSize = NewObject<USizeBox>(this);
				GrenadeSize->SetMinDesiredWidth(310.0f);

				GrenadeSlotBorder = NewObject<UBorder>(this, FName("Auto_Grenade_SlotCard"));
				GrenadeSlotBorder->SetBrush(FSlateColorBrush(FLinearColor::White));
				GrenadeSlotBorder->SetBrushColor(FLinearColor(0.03f, 0.05f, 0.08f, 0.80f));
				GrenadeSlotBorder->SetPadding(FMargin(0.0f, 5.0f, 12.0f, 5.0f));

				UHorizontalBox* GRow = NewObject<UHorizontalBox>(this);

				USizeBox* StripSize = NewObject<USizeBox>(this);
				StripSize->SetWidthOverride(4.0f);
				StripSize->SetHeightOverride(34.0f);
				GrenadeSlotStrip = NewObject<UBorder>(this);
				GrenadeSlotStrip->SetBrush(FSlateColorBrush(FLinearColor::White));
				GrenadeSlotStrip->SetBrushColor(FLinearColor(0.36f, 0.95f, 0.78f, 1.0f));
				StripSize->SetContent(GrenadeSlotStrip);
				if (UHorizontalBoxSlot* SSlot = GRow->AddChildToHorizontalBox(StripSize))
				{
					SSlot->SetPadding(FMargin(0.0f, 0.0f, 8.0f, 0.0f));
					SSlot->SetVerticalAlignment(VAlign_Center);
				}

				UTextBlock* KeyText = NewObject<UTextBlock>(this);
				KeyText->SetText(FText::FromString(TEXT("E")));
				KeyText->SetColorAndOpacity(FSlateColor(FLinearColor(0.36f, 0.95f, 0.78f, 1.0f)));
				FSlateFontInfo KeyFont = KeyText->GetFont();
				KeyFont.Size = 15;
				KeyText->SetFont(KeyFont);
				if (UHorizontalBoxSlot* KSlot = GRow->AddChildToHorizontalBox(KeyText))
				{
					KSlot->SetPadding(FMargin(2.0f, 0.0f, 10.0f, 0.0f));
					KSlot->SetVerticalAlignment(VAlign_Center);
				}

				UBorder* AnemoBadge = NewObject<UBorder>(this);
				AnemoBadge->SetBrush(FSlateColorBrush(FLinearColor::White));
				AnemoBadge->SetBrushColor(FLinearColor(0.05f, 0.20f, 0.16f, 0.95f));
				AnemoBadge->SetPadding(FMargin(7.0f, 2.0f));
				UTextBlock* AnemoText = NewObject<UTextBlock>(this);
				AnemoText->SetText(FText::FromString(TEXT("风")));
				AnemoText->SetColorAndOpacity(FSlateColor(FLinearColor(0.36f, 0.95f, 0.78f, 1.0f)));
				FSlateFontInfo AnemoFont = AnemoText->GetFont();
				AnemoFont.Size = 12;
				AnemoText->SetFont(AnemoFont);
				AnemoBadge->SetContent(AnemoText);
				if (UHorizontalBoxSlot* BSlot = GRow->AddChildToHorizontalBox(AnemoBadge))
				{
					BSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
					BSlot->SetVerticalAlignment(VAlign_Center);
				}

				UVerticalBox* GInfoCol = NewObject<UVerticalBox>(this);
				UTextBlock* GName = NewObject<UTextBlock>(this);
				GName->SetText(FText::FromString(TEXT("聚怪手雷")));
				GName->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f)));
				FSlateFontInfo GNameFont = GName->GetFont();
				GNameFont.Size = 13;
				GName->SetFont(GNameFont);
				GInfoCol->AddChildToVerticalBox(GName);

				GrenadeStatusText = NewObject<UTextBlock>(this);
				GrenadeStatusText->SetText(FText::FromString(TEXT("长按 [E] 预瞄投掷")));
				GrenadeStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.80f, 0.86f, 0.90f)));
				FSlateFontInfo GStatFont = GrenadeStatusText->GetFont();
				GStatFont.Size = 11;
				GrenadeStatusText->SetFont(GStatFont);
				GInfoCol->AddChildToVerticalBox(GrenadeStatusText);

				if (UHorizontalBoxSlot* InfoSlot = GRow->AddChildToHorizontalBox(GInfoCol))
				{
					InfoSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
					InfoSlot->SetVerticalAlignment(VAlign_Center);
					InfoSlot->SetPadding(FMargin(0.0f, 0.0f, 10.0f, 0.0f));
				}

				GrenadeCountText = NewObject<UTextBlock>(this);
				GrenadeCountText->SetText(FText::FromString(TEXT("3 / 3")));
				GrenadeCountText->SetJustification(ETextJustify::Right);
				GrenadeCountText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f)));
				GrenadeCountText->SetShadowOffset(FVector2D(1.0f, 1.0f));
				GrenadeCountText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
				FSlateFontInfo GCountFont = GrenadeCountText->GetFont();
				GCountFont.Size = 16;
				GrenadeCountText->SetFont(GCountFont);
				if (UHorizontalBoxSlot* CSlot = GRow->AddChildToHorizontalBox(GrenadeCountText))
				{
					CSlot->SetVerticalAlignment(VAlign_Center);
					CSlot->SetHorizontalAlignment(HAlign_Right);
				}

				GrenadeSlotBorder->SetContent(GRow);
				GrenadeSize->SetContent(GrenadeSlotBorder);

				if (UVerticalBoxSlot* GVSlot = WeaponRackContainer->AddChildToVerticalBox(GrenadeSize))
				{
					GVSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 6.0f));
				}
			}

			// 底部快捷键提示行
			UTextBlock* HintText = NewObject<UTextBlock>(this);
			HintText->SetText(FText::FromString(TEXT("[1 / 2] 切枪   ·   [R] 换弹   ·   [E] 手雷   ·   [F] 交互   ·   [Esc] 菜单")));
			HintText->SetJustification(ETextJustify::Right);
			HintText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.78f, 0.88f, 0.80f)));
			FSlateFontInfo HintFont = HintText->GetFont();
			HintFont.Size = 11;
			HintText->SetFont(HintFont);
			if (UVerticalBoxSlot* HSlot = WeaponRackContainer->AddChildToVerticalBox(HintText))
			{
				HSlot->SetHorizontalAlignment(HAlign_Right);
			}

			if (UCanvasPanelSlot* RackSlot = RootCanvas->AddChildToCanvas(WeaponRackContainer))
			{
				RackSlot->SetAnchors(FAnchors(1.0f, 1.0f, 1.0f, 1.0f));
				RackSlot->SetAlignment(FVector2D(1.0f, 1.0f));
				RackSlot->SetPosition(FVector2D(-26.0f, -26.0f));
				RackSlot->SetAutoSize(true);
				RackSlot->SetZOrder(8);
			}
		}
	}

	UpdatePlayerHealthBarDisplay(CachedPlayerHealth, CachedPlayerMaxHealth);
	UpdateWeaponSlotsDisplay();
	UpdateGrenadeSlotDisplay(CachedGrenadeCount, CachedMaxGrenadeCount, bWasAimingGrenade);
}

void ULSHUDWidget::UpdatePlayerHealthBarDisplay(float CurrentHealth, float MaxHealth)
{
	CachedPlayerHealth = CurrentHealth;
	CachedPlayerMaxHealth = MaxHealth;

	if (!bEnableProceduralCombatHUD)
	{
		return;
	}

	const float SafeMax = FMath::Max(1.0f, MaxHealth);
	const float Ratio = FMath::Clamp(CurrentHealth / SafeMax, 0.0f, 1.0f);
	const bool bIsLow = (Ratio <= 0.2f);

	if (PlayerHealthBar)
	{
		PlayerHealthBar->SetPercent(Ratio);
		PlayerHealthBar->SetFillColorAndOpacity(bIsLow ? HealthBarLowColor : HealthBarNormalColor);
	}
	if (PlayerHealthValueText)
	{
		PlayerHealthValueText->SetText(FText::FromString(FString::Printf(TEXT("%.0f / %.0f"),
			FMath::Max(0.0f, CurrentHealth), SafeMax)));
		PlayerHealthValueText->SetColorAndOpacity(FSlateColor(bIsLow
			? FLinearColor(1.0f, 0.35f, 0.35f, 1.0f)
			: FLinearColor(0.96f, 0.98f, 1.0f, 1.0f)));
	}
}

void ULSHUDWidget::SetupObjectiveHUD()
{
	if (!bEnableObjectiveTrackerHUD)
	{
		return;
	}

	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas || ObjectivePanelContainer)
	{
		return;
	}

	ObjectivePanelContainer = NewObject<UBorder>(this, FName("Auto_Objective_Panel"));
	if (!ObjectivePanelContainer)
	{
		return;
	}

	ObjectivePanelContainer->SetBrush(FSlateColorBrush(FLinearColor::White));
	ObjectivePanelContainer->SetBrushColor(FLinearColor(0.04f, 0.06f, 0.09f, 0.78f));
	ObjectivePanelContainer->SetPadding(FMargin(14.0f, 9.0f));
	ObjectivePanelContainer->SetVisibility(ESlateVisibility::HitTestInvisible);

	UVerticalBox* VBox = NewObject<UVerticalBox>(this);

	ObjectiveWaveText = NewObject<UTextBlock>(this, FName("Auto_Objective_WaveText"));
	ObjectiveWaveText->SetText(FText::FromString(TEXT("加载波次中...")));
	ObjectiveWaveText->SetColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.98f, 1.0f, 1.0f)));
	ObjectiveWaveText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	ObjectiveWaveText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	FSlateFontInfo WaveFont = ObjectiveWaveText->GetFont();
	WaveFont.Size = 14;
	ObjectiveWaveText->SetFont(WaveFont);
	if (UVerticalBoxSlot* WSlot = VBox->AddChildToVerticalBox(ObjectiveWaveText))
	{
		WSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 4.0f));
	}

	ObjectiveWaypointText = NewObject<UTextBlock>(this, FName("Auto_Objective_WaypointText"));
	ObjectiveWaypointText->SetText(FText::FromString(TEXT("正在定位撤离点与补给箱...")));
	ObjectiveWaypointText->SetColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.84f, 0.92f, 0.95f)));
	ObjectiveWaypointText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	ObjectiveWaypointText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	FSlateFontInfo WayFont = ObjectiveWaypointText->GetFont();
	WayFont.Size = 12;
	ObjectiveWaypointText->SetFont(WayFont);
	VBox->AddChildToVerticalBox(ObjectiveWaypointText);

	ObjectiveCoreText = NewObject<UTextBlock>(this, FName("Auto_Objective_CoreText"));
	ObjectiveCoreText->SetText(FText::FromString(TEXT("防守核心：--")));
	ObjectiveCoreText->SetColorAndOpacity(FSlateColor(FLinearColor(0.42f, 0.95f, 0.82f, 1.0f)));
	ObjectiveCoreText->SetShadowOffset(FVector2D(1.0f, 1.0f));
	ObjectiveCoreText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
	FSlateFontInfo CoreFont = ObjectiveCoreText->GetFont();
	CoreFont.Size = 12;
	ObjectiveCoreText->SetFont(CoreFont);
	ObjectiveCoreText->SetVisibility(ESlateVisibility::Collapsed);
	if (UVerticalBoxSlot* CTextSlot = VBox->AddChildToVerticalBox(ObjectiveCoreText))
	{
		CTextSlot->SetPadding(FMargin(0.0f, 6.0f, 0.0f, 3.0f));
	}

	ObjectiveCoreHealthBar = NewObject<UProgressBar>(this, FName("Auto_Objective_CoreHealthBar"));
	ObjectiveCoreHealthBar->SetPercent(1.0f);
	ObjectiveCoreHealthBar->SetFillColorAndOpacity(FLinearColor(0.18f, 0.92f, 0.68f, 1.0f));
	ObjectiveCoreHealthBar->SetVisibility(ESlateVisibility::Collapsed);
	if (UVerticalBoxSlot* CBarSlot = VBox->AddChildToVerticalBox(ObjectiveCoreHealthBar))
	{
		CBarSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 2.0f));
	}

	ObjectivePanelContainer->SetContent(VBox);

	if (UCanvasPanelSlot* PanelSlot = RootCanvas->AddChildToCanvas(ObjectivePanelContainer))
	{
		PanelSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.0f, 0.0f));
		PanelSlot->SetAlignment(FVector2D(0.0f, 0.0f));
		PanelSlot->SetPosition(FVector2D(24.0f, 42.0f));
		PanelSlot->SetAutoSize(true);
		PanelSlot->SetZOrder(8);
	}
}

void ULSHUDWidget::RefreshObjectiveActorCache()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	CachedSpawners.Reset();
	for (ALSEnemySpawner* Spawner : TActorRange<ALSEnemySpawner>(World))
	{
		if (IsValid(Spawner)) CachedSpawners.Add(Spawner);
	}

	CachedExtractionPoints.Reset();
	for (ALSExtractionPoint* Point : TActorRange<ALSExtractionPoint>(World))
	{
		if (IsValid(Point)) CachedExtractionPoints.Add(Point);
	}

	CachedSupplyPoints.Reset();
	for (ALSAmmoSupplyPoint* Supply : TActorRange<ALSAmmoSupplyPoint>(World))
	{
		if (IsValid(Supply)) CachedSupplyPoints.Add(Supply);
	}

	CachedDefenseCore = nullptr;
	for (ALSDefenseCore* Core : TActorRange<ALSDefenseCore>(World))
	{
		if (IsValid(Core))
		{
			CachedDefenseCore = Core;
			break;
		}
	}

	ObjectiveActorCacheAge = 0.0f;
}

void ULSHUDWidget::UpdateObjectiveTrackerHUD(float DeltaTime)
{
	if (!bEnableObjectiveTrackerHUD || !ObjectiveWaveText || !ObjectiveWaypointText)
	{
		return;
	}

	ObjectiveActorCacheAge += DeltaTime;
	ObjectiveRefreshAccumulator += DeltaTime;
	if (ObjectiveRefreshAccumulator < ObjectiveRefreshInterval)
	{
		return;
	}
	ObjectiveRefreshAccumulator = 0.0f;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ObjectiveActorCacheAge >= 2.0f || (CachedSpawners.IsEmpty() && CachedExtractionPoints.IsEmpty()))
	{
		RefreshObjectiveActorCache();
	}

	// 1. 统计波次进度与场上实时存活敌人
	int32 TotalSpawners = 0;
	int32 ClearedSpawners = 0;
	int32 ActiveSpawners = 0;
	int32 HighestWave = 0;
	int32 HighestMaxWaves = 0;

	for (const TWeakObjectPtr<ALSEnemySpawner>& Ptr : CachedSpawners)
	{
		if (const ALSEnemySpawner* Spawner = Ptr.Get())
		{
			TotalSpawners++;
			if (Spawner->IsSpawnerCleared())
			{
				ClearedSpawners++;
			}
			else if (Spawner->IsSpawnerActive())
			{
				ActiveSpawners++;
			}
			HighestWave = FMath::Max(HighestWave, Spawner->GetCurrentWave());
			HighestMaxWaves = FMath::Max(HighestMaxWaves, Spawner->GetMaxWaves());
		}
	}

	int32 AliveEnemies = 0;
	for (const ALSEnemyBase* Enemy : TActorRange<ALSEnemyBase>(World))
	{
		if (IsValid(Enemy) && !Enemy->IsDead())
		{
			AliveEnemies++;
		}
	}

	const ALSGameState* GS = World->GetGameState<ALSGameState>();
	const int32 TotalKills = GS ? GS->GetTotalEnemiesKilled() : 0;

	const FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(World, true);
	const bool bIsTrainingMapIdle = CurrentLevelName.Equals(TEXT("ThirdPersonMap"), ESearchCase::IgnoreCase)
		&& ActiveSpawners == 0 && HighestWave == 0 && ClearedSpawners == 0;

	if (bIsTrainingMapIdle)
	{
		ObjectiveWaveText->SetText(FText::FromString(FString::Printf(
			TEXT("训练模式 · 按 [T] 生成测试敌人   |   场上敌人: %d   |   击杀: %d"), AliveEnemies, TotalKills)));
		ObjectiveWaveText->SetColorAndOpacity(FSlateColor(FLinearColor(0.82f, 0.94f, 1.0f, 1.0f)));
	}
	else if (TotalSpawners > 0)
	{
		const bool bAllCleared = (ClearedSpawners >= TotalSpawners);
		if (bAllCleared && AliveEnemies == 0)
		{
			const FString ClearedStr = CachedDefenseCore.IsValid()
				? FString::Printf(TEXT("✅ 全部波次已清空   |   总击杀: %d"), TotalKills)
				: FString::Printf(TEXT("✅ 波次已清空 · 前往撤离点   |   总击杀: %d"), TotalKills);
			ObjectiveWaveText->SetText(FText::FromString(ClearedStr));
			ObjectiveWaveText->SetColorAndOpacity(FSlateColor(FLinearColor(0.35f, 1.0f, 0.65f, 1.0f)));
		}
		else if (ActiveSpawners > 0 || HighestWave > 0)
		{
			const FString WaveCapStr = (HighestMaxWaves > 0)
				? FString::Printf(TEXT("%d / %d"), FMath::Max(1, HighestWave), HighestMaxWaves)
				: FString::Printf(TEXT("第 %d 波"), FMath::Max(1, HighestWave));
			ObjectiveWaveText->SetText(FText::FromString(FString::Printf(
				TEXT("波次 %s   |   剩余敌人: %d   |   击杀: %d"),
				*WaveCapStr, AliveEnemies, TotalKills)));
			ObjectiveWaveText->SetColorAndOpacity(FSlateColor(AliveEnemies > 0
				? FLinearColor(1.0f, 0.84f, 0.36f, 1.0f)
				: FLinearColor(0.88f, 0.96f, 1.0f, 1.0f)));
		}
		else
		{
			ObjectiveWaveText->SetText(FText::FromString(FString::Printf(
				TEXT("⏳ 靠近刷怪点触发波次   |   场上敌人: %d"), AliveEnemies)));
			ObjectiveWaveText->SetColorAndOpacity(FSlateColor(FLinearColor(0.82f, 0.90f, 0.98f, 1.0f)));
		}
	}
	else
	{
		ObjectiveWaveText->SetText(FText::FromString(FString::Printf(
			TEXT("波次防守   |   剩余敌人: %d   |   击杀: %d"), AliveEnemies, TotalKills)));
		ObjectiveWaveText->SetColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f)));
	}

	// 2. 撤离点与补给箱相对视角方位及米数指引
	APawn* ViewerPawn = GetOwningPlayerPawn();
	APlayerController* OwningPC = GetOwningPlayer();
	if (!ViewerPawn || !OwningPC)
	{
		ObjectiveWaypointText->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	const FVector ViewerLoc = ViewerPawn->GetActorLocation();
	const float CamYaw = OwningPC->GetControlRotation().Yaw;

	TArray<FString> WaypointParts;

	bool bHasLockedExt = false;
	const ALSExtractionPoint* NearestExt = nullptr;
	float BestExtDistSq = MAX_flt;
	for (const TWeakObjectPtr<ALSExtractionPoint>& Ptr : CachedExtractionPoints)
	{
		if (const ALSExtractionPoint* Ext = Ptr.Get())
		{
			if (!Ext->bIsActive)
			{
				bHasLockedExt = true;
				continue;
			}
			const float D2 = FVector::DistSquared2D(ViewerLoc, Ext->GetActorLocation());
			if (D2 < BestExtDistSq)
			{
				BestExtDistSq = D2;
				NearestExt = Ext;
			}
		}
	}

	if (ObjectiveCoreText && ObjectiveCoreHealthBar)
	{
		if (const ALSDefenseCore* Core = CachedDefenseCore.Get())
		{
			const float Ratio = Core->GetHealthRatio();
			const int32 CurrHP = FMath::Max(0, FMath::CeilToInt(Core->GetCurrentHealth()));
			const int32 MaxHP = FMath::Max(1, FMath::CeilToInt(Core->GetMaxHealth()));
			const int32 Pct = FMath::RoundToInt(Ratio * 100.0f);

			FString CoreStatus = Core->IsDestroyed()
				? FString::Printf(TEXT("%s：已摧毁 (0%%)"), *Core->GetCoreDisplayName().ToString())
				: FString::Printf(TEXT("%s：%d / %d (%d%%)"), *Core->GetCoreDisplayName().ToString(), CurrHP, MaxHP, Pct);

			if (!NearestExt && !Core->IsDestroyed())
			{
				CoreStatus += bHasLockedExt ? TEXT(" | 撤离：清场解锁") : TEXT(" | 清完所有波次获胜");
			}

			const FLinearColor BarColor = Core->IsDestroyed()
				? FLinearColor(0.55f, 0.12f, 0.12f, 1.0f)
				: (Ratio > 0.5f
					? FLinearColor(0.18f, 0.92f, 0.68f, 1.0f)
					: (Ratio > 0.25f ? FLinearColor(0.98f, 0.72f, 0.18f, 1.0f) : FLinearColor(0.95f, 0.22f, 0.22f, 1.0f)));

			ObjectiveCoreText->SetText(FText::FromString(CoreStatus));
			ObjectiveCoreText->SetColorAndOpacity(FSlateColor(BarColor));
			ObjectiveCoreText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);

			ObjectiveCoreHealthBar->SetPercent(Ratio);
			ObjectiveCoreHealthBar->SetFillColorAndOpacity(BarColor);
			ObjectiveCoreHealthBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		else
		{
			ObjectiveCoreText->SetVisibility(ESlateVisibility::Collapsed);
			ObjectiveCoreHealthBar->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (NearestExt)
	{
		if (BestExtDistSq <= FMath::Square(350.0f))
		{
			WaypointParts.Add(TEXT("撤离点 · 已到达区域"));
		}
		else
		{
			WaypointParts.Add(FormatDirectionalWaypoint(ViewerLoc, CamYaw, NearestExt->GetActorLocation(), TEXT("撤离点")));
		}
	}

	const ALSAmmoSupplyPoint* NearestSupply = nullptr;
	float BestSupplyDistSq = MAX_flt;
	for (const TWeakObjectPtr<ALSAmmoSupplyPoint>& Ptr : CachedSupplyPoints)
	{
		if (const ALSAmmoSupplyPoint* Sup = Ptr.Get())
		{
			const float D2 = FVector::DistSquared2D(ViewerLoc, Sup->GetActorLocation());
			if (D2 < BestSupplyDistSq)
			{
				BestSupplyDistSq = D2;
				NearestSupply = Sup;
			}
		}
	}
	if (NearestSupply)
	{
		FString Suffix;
		if (NearestSupply->IsDepleted())
		{
			Suffix = TEXT("(已耗尽)");
		}
		else if (!NearestSupply->IsAvailable())
		{
			Suffix = FString::Printf(TEXT("(冷却%ds)"), FMath::Max(1, FMath::CeilToInt(NearestSupply->GetRemainingCooldown())));
		}
		WaypointParts.Add(FormatDirectionalWaypoint(ViewerLoc, CamYaw, NearestSupply->GetActorLocation(), TEXT("弹药箱"), Suffix));
	}

	if (WaypointParts.IsEmpty())
	{
		ObjectiveWaypointText->SetVisibility(ESlateVisibility::Collapsed);
	}
	else
	{
		ObjectiveWaypointText->SetText(FText::FromString(FString::Join(WaypointParts, TEXT("   ·   "))));
		ObjectiveWaypointText->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

void ULSHUDWidget::UpdateCharacterStaminaArc(float DeltaTime)
{
	if (!bEnableCharacterStaminaArc || !BoundCharacter || BoundCharacter->IsDead() || BoundCharacter->IsExtracted())
	{
		StaminaArcAlpha = 0.0f;
		bHasValidStaminaArcPos = false;
		return;
	}

	if (BoundStaminaComp)
	{
		CachedStaminaRatio = BoundStaminaComp->GetStaminaRatio();
		if (CachedStaminaRatio >= 0.15f)
		{
			bStaminaExhaustedVisual = false;
		}
	}

	if (CachedStaminaRatio < 0.999f)
	{
		StaminaFullHoldTimer = StaminaArcFadeOutDelay;
	}
	else if (StaminaFullHoldTimer > 0.0f)
	{
		StaminaFullHoldTimer = FMath::Max(0.0f, StaminaFullHoldTimer - DeltaTime);
	}

	const bool bShouldShow = (!bHideStaminaArcWhenFull || CachedStaminaRatio < 0.999f || StaminaFullHoldTimer > 0.0f);
	const float TargetAlpha = bShouldShow ? 1.0f : 0.0f;
	StaminaArcAlpha = FMath::FInterpTo(StaminaArcAlpha, TargetAlpha, DeltaTime, bShouldShow ? 16.0f : 6.0f);

	if (StaminaArcAlpha <= 0.01f)
	{
		bHasValidStaminaArcPos = false;
		return;
	}

	if (APlayerController* OwningPC = GetOwningPlayer())
	{
		const FRotator CamYaw(0.0f, OwningPC->GetControlRotation().Yaw, 0.0f);
		const FVector CamRight = FRotationMatrix(CamYaw).GetUnitAxis(EAxis::Y);
		const FVector WorldAnchor = BoundCharacter->GetActorLocation()
			+ CamRight * StaminaArcSideOffsetCm
			+ FVector(0.0f, 0.0f, StaminaArcHeightOffsetCm);
		bHasValidStaminaArcPos = UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(OwningPC, WorldAnchor, StaminaArcScreenPos, true);
	}
	else
	{
		bHasValidStaminaArcPos = false;
	}
}

void ULSHUDWidget::UpdateGrenadeSlotDisplay(int32 CurrentCount, int32 MaxCount, bool bAimingThrow)
{
	CachedGrenadeCount = CurrentCount;
	CachedMaxGrenadeCount = FMath::Max(1, MaxCount);
	bWasAimingGrenade = bAimingThrow;

	if (!bEnableProceduralCombatHUD || !GrenadeSlotBorder)
	{
		return;
	}

	const bool bHasAny = (CachedGrenadeCount > 0);
	const FLinearColor AnemoAccent(0.36f, 0.95f, 0.78f, 1.0f);
	const FLinearColor AimingTint(0.10f, 0.24f, 0.22f, 0.94f);
	const FLinearColor IdleTint(0.03f, 0.05f, 0.08f, 0.80f);

	GrenadeSlotBorder->SetRenderOpacity(bHasAny ? 1.0f : 0.55f);
	GrenadeSlotBorder->SetBrushColor(bAimingThrow ? AimingTint : IdleTint);

	if (GrenadeSlotStrip)
	{
		GrenadeSlotStrip->SetBrushColor(bHasAny ? AnemoAccent : FLinearColor(0.45f, 0.48f, 0.52f, 0.8f));
	}

	if (GrenadeStatusText)
	{
		if (!bHasAny)
		{
			GrenadeStatusText->SetText(FText::FromString(TEXT("手雷已耗尽")));
			GrenadeStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.40f, 0.35f, 0.95f)));
		}
		else if (bAimingThrow)
		{
			GrenadeStatusText->SetText(FText::FromString(TEXT("预瞄抛物线 · 松开 [E] 投掷")));
			GrenadeStatusText->SetColorAndOpacity(FSlateColor(AnemoAccent));
		}
		else
		{
			GrenadeStatusText->SetText(FText::FromString(TEXT("长按 [E] 预瞄投掷")));
			GrenadeStatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.68f, 0.80f, 0.86f, 0.90f)));
		}
	}

	if (GrenadeCountText)
	{
		GrenadeCountText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), CachedGrenadeCount, CachedMaxGrenadeCount)));
		GrenadeCountText->SetColorAndOpacity(FSlateColor(bHasAny
			? (bAimingThrow ? AnemoAccent : FLinearColor(0.95f, 0.98f, 1.0f, 1.0f))
			: FLinearColor(1.0f, 0.35f, 0.30f, 1.0f)));
	}
}

void ULSHUDWidget::UnbindWeaponSlotListeners()
{
	for (int32 i = 0; i < 2; ++i)
	{
		if (ALSWeaponBase* Weapon = BoundSlotWeapons[i].Get())
		{
			Weapon->OnAmmoChanged.RemoveDynamic(this, &ULSHUDWidget::HandleSlotWeaponAmmoChanged);
			Weapon->OnReloadStart.RemoveDynamic(this, &ULSHUDWidget::HandleSlotWeaponReloadStateChanged);
			Weapon->OnReloadEnd.RemoveDynamic(this, &ULSHUDWidget::HandleSlotWeaponReloadStateChanged);
		}
		BoundSlotWeapons[i].Reset();
	}
}

void ULSHUDWidget::RefreshWeaponSlots()
{
	UnbindWeaponSlotListeners();

	if (CachedWeaponComp)
	{
		ALSWeaponBase* SlotTargets[2] = { CachedWeaponComp->GetPrimaryWeapon(), CachedWeaponComp->GetSecondaryWeapon() };
		for (int32 i = 0; i < 2; ++i)
		{
			if (ALSWeaponBase* Weapon = SlotTargets[i])
			{
				BoundSlotWeapons[i] = Weapon;
				Weapon->OnAmmoChanged.AddDynamic(this, &ULSHUDWidget::HandleSlotWeaponAmmoChanged);
				Weapon->OnReloadStart.AddDynamic(this, &ULSHUDWidget::HandleSlotWeaponReloadStateChanged);
				Weapon->OnReloadEnd.AddDynamic(this, &ULSHUDWidget::HandleSlotWeaponReloadStateChanged);
			}
		}
	}

	UpdateWeaponSlotsDisplay();
}

void ULSHUDWidget::HandleSlotWeaponAmmoChanged(int32 CurrentAmmo, int32 MagazineSize, int32 ReserveAmmo)
{
	UpdateWeaponSlotsDisplay();
}

void ULSHUDWidget::HandleSlotWeaponReloadStateChanged()
{
	UpdateWeaponSlotsDisplay();
}

void ULSHUDWidget::UpdateWeaponSlotsDisplay()
{
	if (!bEnableProceduralCombatHUD)
	{
		return;
	}

	ALSWeaponBase* ActiveWeapon = CachedWeaponComp ? CachedWeaponComp->GetCurrentWeapon() : CurrentBoundWeapon.Get();

	for (int32 i = 0; i < 2; ++i)
	{
		FLSHUDWeaponSlotWidgets& Card = WeaponSlotCards[i];
		ALSWeaponBase* Weapon = BoundSlotWeapons[i].Get();
		if (!Weapon && CachedWeaponComp)
		{
			Weapon = (i == 0) ? CachedWeaponComp->GetPrimaryWeapon() : CachedWeaponComp->GetSecondaryWeapon();
		}

		if (!Card.CardBorder)
		{
			continue;
		}

		if (!Weapon)
		{
			Card.CardBorder->SetRenderOpacity(0.45f);
			if (Card.WeaponNameText) Card.WeaponNameText->SetText(FText::FromString(TEXT("空槽位")));
			if (Card.AmmoText) Card.AmmoText->SetText(FText::FromString(TEXT("-- / --")));
			if (Card.WeaponIconImage) Card.WeaponIconImage->SetVisibility(ESlateVisibility::Collapsed);
			if (Card.FallbackEmblemBorder) Card.FallbackEmblemBorder->SetVisibility(ESlateVisibility::Collapsed);
			if (Card.ElementBadgeBorder) Card.ElementBadgeBorder->SetVisibility(ESlateVisibility::Collapsed);
			continue;
		}

		const bool bIsActive = (Weapon == ActiveWeapon);
		const FGameplayTag ElemTag = Weapon->GetElementTag();
		const FLSElementAuraBadgeStyle* ElemStyle = ElemTag.IsValid() ? WeaponElementStyles.Find(ElemTag) : nullptr;
		const FLinearColor ElemTint = ElemStyle ? ElemStyle->TintColor : FLinearColor(0.82f, 0.88f, 0.95f, 1.0f);
		const FLinearColor ElemBg = ElemStyle ? ElemStyle->BackgroundColor : FLinearColor(0.12f, 0.14f, 0.18f, 0.95f);

		Card.CardBorder->SetRenderOpacity(bIsActive ? 1.0f : 0.62f);
		Card.CardBorder->SetBrushColor(bIsActive
			? FLinearColor(0.06f, 0.09f, 0.14f, 0.90f)
			: FLinearColor(0.03f, 0.04f, 0.06f, 0.68f));

		if (Card.AccentStrip)
		{
			Card.AccentStrip->SetBrushColor(bIsActive ? ElemTint : FLinearColor(ElemTint.R * 0.45f, ElemTint.G * 0.45f, ElemTint.B * 0.45f, 0.7f));
		}

		if (Card.SlotIndexText)
		{
			Card.SlotIndexText->SetColorAndOpacity(FSlateColor(bIsActive ? ElemTint : FLinearColor(0.65f, 0.70f, 0.78f, 0.85f)));
		}

		if (Card.WeaponNameText)
		{
			const FText& DisplayName = Weapon->GetWeaponDisplayName();
			Card.WeaponNameText->SetText(DisplayName.IsEmpty() ? FText::FromString(Weapon->GetName()) : DisplayName);
			Card.WeaponNameText->SetColorAndOpacity(FSlateColor(bIsActive
				? FLinearColor(0.98f, 0.99f, 1.0f, 1.0f)
				: FLinearColor(0.75f, 0.80f, 0.88f, 0.90f)));
		}

		// 武器图标：优先武器自身贴图 -> WeaponTypeIcons 配置贴图 -> 类型代号徽章
		UTexture2D* IconTex = Weapon->GetWeaponIcon();
		const FGameplayTag TypeTag = Weapon->GetWeaponTypeTag();
		if (!IconTex && TypeTag.IsValid())
		{
			if (const TObjectPtr<UTexture2D>* FoundTex = WeaponTypeIcons.Find(TypeTag))
			{
				IconTex = FoundTex->Get();
			}
		}

		if (IconTex && Card.WeaponIconImage)
		{
			Card.WeaponIconImage->SetBrushFromTexture(IconTex, false);
			Card.WeaponIconImage->SetColorAndOpacity(bIsActive
				? FLinearColor::LerpUsingHSV(FLinearColor::White, ElemTint, 0.35f)
				: FLinearColor(0.75f, 0.80f, 0.86f, 0.85f));
			Card.WeaponIconImage->SetVisibility(ESlateVisibility::HitTestInvisible);
			if (Card.FallbackEmblemBorder) Card.FallbackEmblemBorder->SetVisibility(ESlateVisibility::Collapsed);
		}
		else
		{
			if (Card.WeaponIconImage) Card.WeaponIconImage->SetVisibility(ESlateVisibility::Collapsed);
			if (Card.FallbackEmblemBorder && Card.FallbackEmblemText)
			{
				FText EmblemLabel = FText::FromString(TEXT("武装"));
				if (const FText* FoundFallback = WeaponTypeFallbackLabels.Find(TypeTag))
				{
					EmblemLabel = *FoundFallback;
				}
				Card.FallbackEmblemText->SetText(EmblemLabel);
				Card.FallbackEmblemText->SetColorAndOpacity(FSlateColor(ElemTint));
				Card.FallbackEmblemBorder->SetBrushColor(ElemBg);
				Card.FallbackEmblemBorder->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}

		// 元素色标显示
		if (Card.ElementBadgeBorder)
		{
			if (ElemTag.IsValid())
			{
				Card.ElementBadgeBorder->SetBrushColor(ElemBg);
				Card.ElementBadgeBorder->SetVisibility(ESlateVisibility::HitTestInvisible);

				if (ElemStyle && ElemStyle->IconTexture && Card.ElementBadgeIcon && Card.ElementBadgeText)
				{
					Card.ElementBadgeIcon->SetBrushFromTexture(ElemStyle->IconTexture, false);
					Card.ElementBadgeIcon->SetColorAndOpacity(ElemTint);
					Card.ElementBadgeIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
					Card.ElementBadgeText->SetVisibility(ESlateVisibility::Collapsed);
				}
				else if (Card.ElementBadgeText)
				{
					if (Card.ElementBadgeIcon) Card.ElementBadgeIcon->SetVisibility(ESlateVisibility::Collapsed);
					FText ElemLabel = ElemStyle ? ElemStyle->DisplayLabel : FText::GetEmpty();
					if (ElemLabel.IsEmpty())
					{
						FString ShortElem;
						ElemTag.ToString().Split(TEXT("."), nullptr, &ShortElem, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
						ElemLabel = FText::FromString(ShortElem);
					}
					Card.ElementBadgeText->SetText(ElemLabel);
					Card.ElementBadgeText->SetColorAndOpacity(FSlateColor(ElemTint));
					Card.ElementBadgeText->SetVisibility(ESlateVisibility::HitTestInvisible);
				}
			}
			else
			{
				Card.ElementBadgeBorder->SetVisibility(ESlateVisibility::Collapsed);
			}
		}

		// 弹药显示（换弹中 / 空弹告警 / 无限备弹）
		if (Card.AmmoText)
		{
			if (Weapon->IsReloading())
			{
				Card.AmmoText->SetText(FText::FromString(TEXT("换弹中...")));
				Card.AmmoText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.82f, 0.25f, 1.0f)));
			}
			else
			{
				const int32 Cur = Weapon->GetCurrentAmmo();
				const FString AmmoStr = Weapon->IsInfiniteAmmo()
					? FString::Printf(TEXT("%d / ∞"), Cur)
					: FString::Printf(TEXT("%d / %d"), Cur, Weapon->GetCurrentReserveAmmo());
				Card.AmmoText->SetText(FText::FromString(AmmoStr));

				const bool bEmpty = (Cur <= 0);
				Card.AmmoText->SetColorAndOpacity(FSlateColor(bEmpty
					? FLinearColor(1.0f, 0.35f, 0.30f, 1.0f)
					: (bIsActive ? FLinearColor(0.98f, 0.99f, 1.0f, 1.0f) : FLinearColor(0.75f, 0.80f, 0.88f, 0.90f))));
			}
		}
	}
}

UButton* ULSHUDWidget::CreateStyledMenuButton(const FName& ButtonName, const FText& ButtonLabel, const FLinearColor& ButtonColor)
{
	UButton* Btn = NewObject<UButton>(this, ButtonName);
	if (!Btn)
	{
		return nullptr;
	}

	auto TintPreserveAlpha = [](const FLinearColor& Base, float Scale) -> FLinearColor
	{
		return FLinearColor(
			FMath::Clamp(Base.R * Scale, 0.0f, 1.0f),
			FMath::Clamp(Base.G * Scale, 0.0f, 1.0f),
			FMath::Clamp(Base.B * Scale, 0.0f, 1.0f),
			Base.A);
	};

	FButtonStyle BtnStyle;
	BtnStyle.SetNormal(FSlateColorBrush(ButtonColor));
	BtnStyle.SetHovered(FSlateColorBrush(TintPreserveAlpha(ButtonColor, 1.28f)));
	BtnStyle.SetPressed(FSlateColorBrush(TintPreserveAlpha(ButtonColor, 0.78f)));
	BtnStyle.SetNormalPadding(FMargin(24.0f, 10.0f));
	BtnStyle.SetPressedPadding(FMargin(24.0f, 11.0f, 24.0f, 9.0f));
	Btn->SetStyle(BtnStyle);

	UTextBlock* BtnText = NewObject<UTextBlock>(this);
	if (BtnText)
	{
		BtnText->SetText(ButtonLabel);
		BtnText->SetJustification(ETextJustify::Center);
		BtnText->SetColorAndOpacity(FSlateColor(FLinearColor(0.98f, 0.99f, 1.0f, 1.0f)));
		BtnText->SetShadowOffset(FVector2D(1.0f, 1.0f));
		BtnText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f));
		FSlateFontInfo FontInfo = BtnText->GetFont();
		FontInfo.Size = 16;
		BtnText->SetFont(FontInfo);
		Btn->SetContent(BtnText);
	}

	RegisteredMenuButtons.Add(Btn);
	return Btn;
}

UBorder* ULSHUDWidget::BuildModalMenuOverlay(
	const FName& OverlayName,
	const FText& TitleText,
	const FLinearColor& TitleColor,
	const FText& DefaultSubtitle,
	TObjectPtr<UTextBlock>& OutSubtitleText,
	const TArray<TPair<FText, FLinearColor>>& ButtonSpecs,
	TArray<UButton*>& OutButtons)
{
	UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget());
	if (!RootCanvas)
	{
		return nullptr;
	}

	UBorder* Backdrop = NewObject<UBorder>(this, OverlayName);
	if (!Backdrop)
	{
		return nullptr;
	}

	Backdrop->SetBrush(FSlateColorBrush(FLinearColor::White));
	Backdrop->SetBrushColor(FLinearColor(0.02f, 0.03f, 0.05f, 0.74f));
	Backdrop->SetHorizontalAlignment(HAlign_Center);
	Backdrop->SetVerticalAlignment(VAlign_Center);
	Backdrop->SetVisibility(ESlateVisibility::Collapsed);

	UBorder* Card = NewObject<UBorder>(this);
	Card->SetBrush(FSlateColorBrush(FLinearColor::White));
	Card->SetBrushColor(FLinearColor(0.06f, 0.08f, 0.12f, 0.95f));
	Card->SetPadding(FMargin(44.0f, 34.0f));

	UVerticalBox* VBox = NewObject<UVerticalBox>(this);

	UTextBlock* TitleBlock = NewObject<UTextBlock>(this);
	TitleBlock->SetText(TitleText);
	TitleBlock->SetJustification(ETextJustify::Center);
	TitleBlock->SetColorAndOpacity(FSlateColor(TitleColor));
	TitleBlock->SetShadowOffset(FVector2D(2.0f, 2.0f));
	TitleBlock->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.9f));
	FSlateFontInfo TitleFont = TitleBlock->GetFont();
	TitleFont.Size = 28;
	TitleBlock->SetFont(TitleFont);
	if (UVerticalBoxSlot* TSlot = VBox->AddChildToVerticalBox(TitleBlock))
	{
		TSlot->SetHorizontalAlignment(HAlign_Center);
		TSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 12.0f));
	}

	OutSubtitleText = NewObject<UTextBlock>(this);
	OutSubtitleText->SetText(DefaultSubtitle);
	OutSubtitleText->SetJustification(ETextJustify::Center);
	OutSubtitleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.84f, 0.89f, 0.95f, 0.95f)));
	FSlateFontInfo SubFont = OutSubtitleText->GetFont();
	SubFont.Size = 15;
	OutSubtitleText->SetFont(SubFont);
	if (UVerticalBoxSlot* SSlot = VBox->AddChildToVerticalBox(OutSubtitleText))
	{
		SSlot->SetHorizontalAlignment(HAlign_Center);
		SSlot->SetPadding(FMargin(0.0f, 0.0f, 0.0f, 26.0f));
	}

	UHorizontalBox* BtnRow = NewObject<UHorizontalBox>(this);
	OutButtons.Reset();
	for (int32 i = 0; i < ButtonSpecs.Num(); ++i)
	{
		const FName BtnName(*FString::Printf(TEXT("%s_Btn_%d"), *OverlayName.ToString(), i));
		if (UButton* Btn = CreateStyledMenuButton(BtnName, ButtonSpecs[i].Key, ButtonSpecs[i].Value))
		{
			OutButtons.Add(Btn);
			if (UHorizontalBoxSlot* BSlot = BtnRow->AddChildToHorizontalBox(Btn))
			{
				const float RightPad = (i + 1 < ButtonSpecs.Num()) ? 16.0f : 0.0f;
				BSlot->SetPadding(FMargin(0.0f, 0.0f, RightPad, 0.0f));
			}
		}
	}

	if (UVerticalBoxSlot* RowSlot = VBox->AddChildToVerticalBox(BtnRow))
	{
		RowSlot->SetHorizontalAlignment(HAlign_Center);
	}

	Card->SetContent(VBox);
	Backdrop->SetContent(Card);

	if (UCanvasPanelSlot* FullSlot = RootCanvas->AddChildToCanvas(Backdrop))
	{
		FullSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		FullSlot->SetOffsets(FMargin(0.0f));
		FullSlot->SetZOrder(50);
	}

	return Backdrop;
}

void ULSHUDWidget::SetupMenuOverlays()
{
	if (!bEnableEndGameAndPauseMenus)
	{
		return;
	}

	const FLinearColor PrimaryBlue(0.14f, 0.45f, 0.72f, 0.95f);
	const FLinearColor ActionTeal(0.14f, 0.62f, 0.48f, 0.95f);
	const FLinearColor DangerGray(0.28f, 0.22f, 0.24f, 0.95f);

	if (!ExtractionSuccessOverlay)
	{
		TArray<TPair<FText, FLinearColor>> Specs = {
			{ FText::FromString(TEXT("再来一局")), ActionTeal },
			{ FText::FromString(TEXT("返回主界面")), PrimaryBlue },
			{ FText::FromString(TEXT("退出游戏")), DangerGray }
		};
		TArray<UButton*> Buttons;
		ExtractionSuccessOverlay = BuildModalMenuOverlay(
			FName("Auto_Overlay_ExtractionSuccess"),
			FText::FromString(TEXT("撤离成功 · VICTORY")),
			FLinearColor(0.35f, 1.0f, 0.65f, 1.0f),
			FText::FromString(TEXT("本局挑战已完成")),
			ExtractionSuccessDetailText,
			Specs,
			Buttons);
		if (Buttons.IsValidIndex(0) && Buttons[0]) Buttons[0]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleRestartMenuClicked);
		if (Buttons.IsValidIndex(1) && Buttons[1]) Buttons[1]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleReturnToMenuClicked);
		if (Buttons.IsValidIndex(2) && Buttons[2]) Buttons[2]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleQuitMenuClicked);
	}

	if (!RaidWipeOverlay)
	{
		TArray<TPair<FText, FLinearColor>> Specs = {
			{ FText::FromString(TEXT("重新开始")), PrimaryBlue },
			{ FText::FromString(TEXT("返回主界面")), FLinearColor(0.20f, 0.30f, 0.44f, 0.95f) },
			{ FText::FromString(TEXT("退出游戏")), DangerGray }
		};
		TArray<UButton*> Buttons;
		RaidWipeOverlay = BuildModalMenuOverlay(
			FName("Auto_Overlay_RaidWipe"),
			FText::FromString(TEXT("挑战失败 · GAME OVER")),
			FLinearColor(1.0f, 0.30f, 0.28f, 1.0f),
			FText::FromString(TEXT("点击重新开始或返回主菜单")),
			RaidWipeDetailText,
			Specs,
			Buttons);
		if (Buttons.IsValidIndex(0) && Buttons[0]) Buttons[0]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleRestartMenuClicked);
		if (Buttons.IsValidIndex(1) && Buttons[1]) Buttons[1]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleReturnToMenuClicked);
		if (Buttons.IsValidIndex(2) && Buttons[2]) Buttons[2]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleQuitMenuClicked);
	}

	if (!PauseMenuOverlay)
	{
		TArray<TPair<FText, FLinearColor>> Specs = {
			{ FText::FromString(TEXT("继续游戏")), ActionTeal },
			{ FText::FromString(TEXT("系统设置")), PrimaryBlue },
			{ FText::FromString(TEXT("重新开始")), FLinearColor(0.18f, 0.36f, 0.56f, 0.95f) },
			{ FText::FromString(TEXT("返回主界面")), FLinearColor(0.20f, 0.30f, 0.44f, 0.95f) },
			{ FText::FromString(TEXT("退出游戏")), DangerGray }
		};
		TArray<UButton*> Buttons;
		PauseMenuOverlay = BuildModalMenuOverlay(
			FName("Auto_Overlay_PauseMenu"),
			FText::FromString(TEXT("游戏暂停 · PAUSED")),
			FLinearColor(0.90f, 0.95f, 1.0f, 1.0f),
			FText::FromString(TEXT("按 [Esc] 继续游戏")),
			PauseMenuDetailText,
			Specs,
			Buttons);
		if (Buttons.IsValidIndex(0) && Buttons[0]) Buttons[0]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleResumeMenuClicked);
		if (Buttons.IsValidIndex(1) && Buttons[1]) Buttons[1]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleSettingsMenuClicked);
		if (Buttons.IsValidIndex(2) && Buttons[2]) Buttons[2]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleRestartMenuClicked);
		if (Buttons.IsValidIndex(3) && Buttons[3]) Buttons[3]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleReturnToMenuClicked);
		if (Buttons.IsValidIndex(4) && Buttons[4]) Buttons[4]->OnClicked.AddDynamic(this, &ULSHUDWidget::HandleQuitMenuClicked);
	}
}

void ULSHUDWidget::SetPauseMenuVisible(bool bVisible)
{
	bIsPauseMenuVisible = bVisible;
	if (!bVisible)
	{
		SetSettingsPanelVisible(false);
	}
	if (bVisible && !PauseMenuOverlay && bEnableEndGameAndPauseMenus)
	{
		SetupMenuOverlays();
	}
	if (PauseMenuOverlay)
	{
		PauseMenuOverlay->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

bool ULSHUDWidget::IsSettingsPanelOpen() const
{
	return PauseSettingsWidget && PauseSettingsWidget->IsVisible();
}

void ULSHUDWidget::SetSettingsPanelVisible(bool bVisible)
{
	if (bVisible && !PauseSettingsWidget)
	{
		if (UCanvasPanel* RootCanvas = Cast<UCanvasPanel>(GetRootWidget()))
		{
			PauseSettingsWidget = CreateWidget<ULSSettingsWidget>(this, ULSSettingsWidget::StaticClass(), TEXT("Auto_Overlay_PauseSettings"));
			if (PauseSettingsWidget)
			{
				PauseSettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
				PauseSettingsWidget->OnSettingsClosed.AddDynamic(this, &ULSHUDWidget::HandleSettingsPanelClosed);
				if (UCanvasPanelSlot* FullSlot = RootCanvas->AddChildToCanvas(PauseSettingsWidget))
				{
					FullSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
					FullSlot->SetOffsets(FMargin(0.0f));
					FullSlot->SetZOrder(60);
				}
			}
		}
	}

	if (PauseSettingsWidget)
	{
		if (bVisible)
		{
			PauseSettingsWidget->RefreshFromSettings();
			PauseSettingsWidget->SetVisibility(ESlateVisibility::Visible);
			PauseSettingsWidget->SetKeyboardFocus();
			if (PauseMenuOverlay)
			{
				PauseMenuOverlay->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
		else
		{
			PauseSettingsWidget->SetVisibility(ESlateVisibility::Collapsed);
			if (PauseMenuOverlay)
			{
				PauseMenuOverlay->SetVisibility(bIsPauseMenuVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
			}
		}
	}
}

void ULSHUDWidget::HandleResumeMenuClicked()
{
	if (ALSPlayerController* PC = GetOwningPlayer<ALSPlayerController>())
	{
		PC->SetPauseMenuOpen(false);
	}
}

void ULSHUDWidget::HandleSettingsMenuClicked()
{
	SetSettingsPanelVisible(true);
}

void ULSHUDWidget::HandleSettingsPanelClosed()
{
	if (PauseMenuOverlay)
	{
		PauseMenuOverlay->SetVisibility(bIsPauseMenuVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void ULSHUDWidget::HandleRestartMenuClicked()
{
	if (ALSPlayerController* PC = GetOwningPlayer<ALSPlayerController>())
	{
		PC->RestartCurrentRaid();
	}
}

void ULSHUDWidget::HandleReturnToMenuClicked()
{
	if (ALSPlayerController* PC = GetOwningPlayer<ALSPlayerController>())
	{
		PC->ReturnToMainMenu();
	}
}

void ULSHUDWidget::HandleQuitMenuClicked()
{
	if (ALSPlayerController* PC = GetOwningPlayer<ALSPlayerController>())
	{
		PC->QuitGameToDesktop();
	}
}

void ULSHUDWidget::HandlePlayerHitFeedback(FVector DamageOrigin, bool bHasDamageOrigin, bool bShieldAbsorbedOnly, float Intensity)
{
	TriggerPlayerHitFeedback(DamageOrigin, bHasDamageOrigin, bShieldAbsorbedOnly, Intensity);
}

void ULSHUDWidget::TriggerPlayerHitFeedback(const FVector& DamageOrigin, bool bHasDamageOrigin, bool bShieldAbsorbedOnly, float Intensity)
{
	if (!bEnablePlayerHitFeedbackHUD)
	{
		return;
	}

	TimeSinceLastPlayerHitFeedback = 0.0f;
	const float ClampedIntensity = FMath::Clamp(Intensity, 0.25f, 1.0f);

	HitVignetteTimeRemaining = FMath::Max(0.05f, HitVignetteDuration);
	HitVignettePeakAlpha = FMath::Max(HitVignettePeakAlpha, HitVignetteMaxAlpha * (0.55f + 0.45f * ClampedIntensity));
	ActiveHitVignetteColor = bShieldAbsorbedOnly ? ShieldHitVignetteColor : HealthHitVignetteColor;

	if (bHasDamageOrigin)
	{
		const int32 MaxCount = FMath::Max(1, MaxDirectionalHitEntries);
		if (ActiveDirectionalHits.Num() >= MaxCount)
		{
			ActiveDirectionalHits.RemoveAt(0);
		}

		FLSHUDDirectionalHitEntry Entry;
		Entry.WorldOrigin = DamageOrigin;
		Entry.TotalDuration = FMath::Max(0.15f, DirectionalHitDuration);
		Entry.TimeRemaining = Entry.TotalDuration;
		Entry.Intensity = ClampedIntensity;
		Entry.bShieldOnly = bShieldAbsorbedOnly;
		ActiveDirectionalHits.Add(Entry);
	}
}

void ULSHUDWidget::UpdatePlayerHitFeedback(float DeltaTime)
{
	TimeSinceLastPlayerHitFeedback += DeltaTime;
	LowHealthPulseTime += DeltaTime;

	if (HitVignetteTimeRemaining > 0.0f)
	{
		HitVignetteTimeRemaining = FMath::Max(0.0f, HitVignetteTimeRemaining - DeltaTime);
		if (HitVignetteTimeRemaining <= KINDA_SMALL_NUMBER)
		{
			HitVignettePeakAlpha = 0.0f;
		}
	}

	for (int32 i = ActiveDirectionalHits.Num() - 1; i >= 0; --i)
	{
		ActiveDirectionalHits[i].TimeRemaining -= DeltaTime;
		if (ActiveDirectionalHits[i].TimeRemaining <= 0.0f)
		{
			ActiveDirectionalHits.RemoveAt(i);
		}
	}
}

int32 ULSHUDWidget::PaintPlayerHitFeedback(const FGeometry& AllottedGeometry, FSlateWindowElementList& OutDrawElements, int32 MaxLayer) const
{
	if (!bEnablePlayerHitFeedbackHUD)
	{
		return MaxLayer;
	}

	const FVector2f ViewSize = AllottedGeometry.GetLocalSize();
	if (ViewSize.X < 16.0f || ViewSize.Y < 16.0f)
	{
		return MaxLayer;
	}

	static const FSlateColorBrush SolidWhiteBrush(FLinearColor::White);
	int32 NextLayer = MaxLayer;

	auto DrawFeatheredEdgeVignette = [&](const FLinearColor& BaseColor, float PeakAlpha)
	{
		if (PeakAlpha <= 0.005f)
		{
			return;
		}

		static constexpr float DepthFracs[4] = { 0.16f, 0.36f, 0.64f, 1.00f };
		static constexpr float LayerAlphas[4] = { 0.48f, 0.28f, 0.14f, 0.06f };
		const float MaxDepth = FMath::Clamp(HitVignetteEdgeDepthPx, 20.0f, FMath::Min(ViewSize.X, ViewSize.Y) * 0.45f);

		++NextLayer;
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const float Depth = MaxDepth * DepthFracs[Step];
			const float SideHeight = FMath::Max(0.0f, ViewSize.Y - 2.0f * Depth);
			FLinearColor Tint = BaseColor;
			Tint.A *= PeakAlpha * LayerAlphas[Step];

			// 上边与下边整宽柔和条带
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				NextLayer,
				AllottedGeometry.ToPaintGeometry(FVector2f(ViewSize.X, Depth), FSlateLayoutTransform(FVector2f(0.0f, 0.0f))),
				&SolidWhiteBrush,
				ESlateDrawEffect::None,
				Tint
			);
			FSlateDrawElement::MakeBox(
				OutDrawElements,
				NextLayer,
				AllottedGeometry.ToPaintGeometry(FVector2f(ViewSize.X, Depth), FSlateLayoutTransform(FVector2f(0.0f, ViewSize.Y - Depth))),
				&SolidWhiteBrush,
				ESlateDrawEffect::None,
				Tint
			);

			// 左右两条扣除上下角重叠区间，避免四角亮度翻倍出现硬接缝
			if (SideHeight > 0.5f)
			{
				FSlateDrawElement::MakeBox(
					OutDrawElements,
					NextLayer,
					AllottedGeometry.ToPaintGeometry(FVector2f(Depth, SideHeight), FSlateLayoutTransform(FVector2f(0.0f, Depth))),
					&SolidWhiteBrush,
					ESlateDrawEffect::None,
					Tint
				);
				FSlateDrawElement::MakeBox(
					OutDrawElements,
					NextLayer,
					AllottedGeometry.ToPaintGeometry(FVector2f(Depth, SideHeight), FSlateLayoutTransform(FVector2f(ViewSize.X - Depth, Depth))),
					&SolidWhiteBrush,
					ESlateDrawEffect::None,
					Tint
				);
			}
		}
	};

	// 1. 低血量呼吸边缘警报
	const float HealthRatio = (CachedPlayerMaxHealth > 0.0f) ? FMath::Clamp(CachedPlayerHealth / CachedPlayerMaxHealth, 0.0f, 1.0f) : 1.0f;
	if (BoundCharacter && !BoundCharacter->IsDead() && HealthRatio > 0.0f && HealthRatio <= LowHealthEdgePulseThreshold)
	{
		const float Severity = 1.0f - FMath::Clamp(HealthRatio / FMath::Max(0.01f, LowHealthEdgePulseThreshold), 0.0f, 1.0f);
		const float PulseWave = 0.55f + 0.45f * (0.5f + 0.5f * FMath::Sin(LowHealthPulseTime * 5.0f));
		const float LowHpAlpha = LowHealthEdgePulseMaxAlpha * (0.45f + 0.55f * Severity) * PulseWave;
		DrawFeatheredEdgeVignette(HealthHitVignetteColor, LowHpAlpha);
	}

	// 2. 瞬时受击红晕（纯护盾吸伤则显示冰青高光脉冲）
	if (HitVignetteTimeRemaining > 0.0f && HitVignetteDuration > KINDA_SMALL_NUMBER && HitVignettePeakAlpha > 0.005f)
	{
		const float Ratio = FMath::Clamp(HitVignetteTimeRemaining / HitVignetteDuration, 0.0f, 1.0f);
		const float InstantAlpha = HitVignettePeakAlpha * FMath::Pow(Ratio, 1.4f);
		DrawFeatheredEdgeVignette(ActiveHitVignetteColor, InstantAlpha);
	}

	// 3. 准星外围受击方向弧形提示（指向攻击者相对摄像机的方位）
	if (!ActiveDirectionalHits.IsEmpty())
	{
		FVector CamLoc = FVector::ZeroVector;
		FRotator CamRot = FRotator::ZeroRotator;
		bool bHasCameraView = false;

		if (APlayerController* PC = GetOwningPlayer())
		{
			if (PC->PlayerCameraManager)
			{
				PC->PlayerCameraManager->GetCameraViewPoint(CamLoc, CamRot);
				bHasCameraView = true;
			}
		}
		if (!bHasCameraView && BoundCharacter)
		{
			CamLoc = BoundCharacter->GetActorLocation();
			CamRot = BoundCharacter->GetViewRotation();
			bHasCameraView = true;
		}

		if (bHasCameraView)
		{
			const FVector2D CamFwd2D = FVector2D(CamRot.Vector()).GetSafeNormal();
			const FVector2D CamRight2D = FVector2D(FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y)).GetSafeNormal();
			const FVector2f Center = ViewSize * 0.5f;
			const float Radius = FMath::Max(32.0f, DirectionalHitArcRadius);
			const float HalfSpanRad = FMath::DegreesToRadians(FMath::Clamp(DirectionalHitArcHalfSpanDeg, 6.0f, 60.0f));

			++NextLayer;
			for (const FLSHUDDirectionalHitEntry& Entry : ActiveDirectionalHits)
			{
				FVector2D Delta2D(Entry.WorldOrigin.X - CamLoc.X, Entry.WorldOrigin.Y - CamLoc.Y);
				if (!Delta2D.Normalize(1.0f))
				{
					continue;
				}

				const float FwdDot = FVector2D::DotProduct(CamFwd2D, Delta2D);
				const float RightDot = FVector2D::DotProduct(CamRight2D, Delta2D);
				const float CenterAngleRad = FMath::Atan2(-FwdDot, RightDot);
				const float LifeAlpha = (Entry.TotalDuration > KINDA_SMALL_NUMBER)
					? FMath::Clamp(Entry.TimeRemaining / Entry.TotalDuration, 0.0f, 1.0f)
					: 0.0f;

				FLinearColor ArcCol = Entry.bShieldOnly ? ShieldHitVignetteColor : DirectionalHitColor;
				ArcCol.A *= FMath::Sqrt(LifeAlpha) * (0.65f + 0.35f * Entry.Intensity);

				constexpr int32 ArcSteps = 10;
				TArray<FVector2f> ArcPoints;
				ArcPoints.Reserve(ArcSteps + 1);
				for (int32 i = 0; i <= ArcSteps; ++i)
				{
					const float T = static_cast<float>(i) / static_cast<float>(ArcSteps);
					const float Angle = FMath::Lerp(CenterAngleRad - HalfSpanRad, CenterAngleRad + HalfSpanRad, T);
					ArcPoints.Emplace(Center.X + FMath::Cos(Angle) * Radius, Center.Y + FMath::Sin(Angle) * Radius);
				}

				// 外圈柔红描边 + 内圈高对比核心线条
				FSlateDrawElement::MakeLines(
					OutDrawElements,
					NextLayer,
					AllottedGeometry.ToPaintGeometry(),
					ArcPoints,
					ESlateDrawEffect::None,
					ArcCol,
					true,
					DirectionalHitArcThickness
				);

				// 方向尖角指示（提示精确来袭方向）
				const float NotchHalfRad = HalfSpanRad * 0.28f;
				const float TipRadius = Radius + 11.0f;
				TArray<FVector2f> ChevronPoints;
				ChevronPoints.Reserve(3);
				ChevronPoints.Emplace(Center.X + FMath::Cos(CenterAngleRad - NotchHalfRad) * Radius, Center.Y + FMath::Sin(CenterAngleRad - NotchHalfRad) * Radius);
				ChevronPoints.Emplace(Center.X + FMath::Cos(CenterAngleRad) * TipRadius, Center.Y + FMath::Sin(CenterAngleRad) * TipRadius);
				ChevronPoints.Emplace(Center.X + FMath::Cos(CenterAngleRad + NotchHalfRad) * Radius, Center.Y + FMath::Sin(CenterAngleRad + NotchHalfRad) * Radius);

				FSlateDrawElement::MakeLines(
					OutDrawElements,
					NextLayer + 1,
					AllottedGeometry.ToPaintGeometry(),
					MoveTemp(ChevronPoints),
					ESlateDrawEffect::None,
					ArcCol,
					true,
					FMath::Max(2.0f, DirectionalHitArcThickness * 0.8f)
				);
			}
			++NextLayer;
		}
	}

	return NextLayer;
}