#include "LSPlayerController.h"
#include "Core/LSDebugHelpers.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "LSCharacterBase.h"
#include "LSCameraComponent.h"
#include "LSMovementComponent.h"
#include "Weapon/LSWeaponComponent.h"
#include "Blueprint/UserWidget.h"
#include "Character/LSSkillComponent.h"
#include "Weapon/LSGrenadeBase.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UI/LSUHDWidget.h"
#include "Weapon/LSThrowableComponent.h"
#include "Extraction/ULSBackpackComponent.h"
#include "Extraction/LSExtractionTypes.h"
#include "Extraction/ULSCorrosionComponent.h"
#include "Enemy/LSEnemyBase.h"
#include "InputMappingContext.h"
#include "Engine/OverlapResult.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Core/LSGameState.h"
#include "Core/LSGameInstance.h"
#include "Core/LSGameUserSettings.h"
#include "UObject/ConstructorHelpers.h"
ALSPlayerController::ALSPlayerController()
{
	bShowMouseCursor = false;
	BackpackComponent = CreateDefaultSubobject<ULSBackpackComponent>(TEXT("BackpackComponent"));
	CorrosionComponent = CreateDefaultSubobject<ULSCorrosionComponent>(TEXT("CorrosionComponent"));

	// 在 CDO 注册硬引用，确保打包 Cook 阶段必定包含 HUD 与默认敌人蓝图
	static ConstructorHelpers::FClassFinder<UUserWidget> HUDWidgetFinder(TEXT("/Game/UI/WBP_LSUHD"));
	if (HUDWidgetFinder.Succeeded())
	{
		HUDWidgetClass = HUDWidgetFinder.Class;
	}

	static ConstructorHelpers::FClassFinder<ALSEnemyBase> DebugEnemyFinder(TEXT("/Game/Enemes/BP_Enemy"));
	if (DebugEnemyFinder.Succeeded())
	{
		DebugEnemyClass = DebugEnemyFinder.Class;
	}
}

void ALSPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALSPlayerController, bHasExtracted);
}

void ALSPlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	//默认进入纯游戏战斗输入模式
	SwitchToGameInputMode();
	
	if (IsLocalController())
	{
		const bool bHasInteractMapping = IsInputActionMappedInDefaultContext(IA_Interact);
		const FColor StatusColor = (IA_Interact && bHasInteractMapping && DefaultMappingContext) ? FColor::Green : FColor::Yellow;
		LS_SCREEN_DEBUG(1100, 8.0f, StatusColor, 
			FString::Printf(TEXT("🎮 [LumiSpark] 控制器就绪 | IA_Interact: %s | IMC映射: %s | IMC: %s"), 
				IA_Interact ? TEXT("已配置") : TEXT("❌未配置(请检查BP_LSPlayerController)"),
				bHasInteractMapping ? TEXT("已映射") : TEXT("❌未映射(请检查IMC_Default)"),
				DefaultMappingContext ? TEXT("已配置") : TEXT("❌未配置(NULL)")));
	}
	if (IsLocalController())
	{
		// 如果蓝图没配，C++ 自动去把刚才做好的 WBP_LSUHD 加载出来！
		if (!HUDWidgetClass)
		{
			HUDWidgetClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/WBP_LSUHD.WBP_LSUHD_C"));
		}
		if (HUDWidgetClass && !HUDWidgetInstance)
		{
			HUDWidgetInstance = CreateWidget<UUserWidget>(this, HUDWidgetClass);
			if (HUDWidgetInstance)
			{
				HUDWidgetInstance->AddToViewport();
				UE_LOG(LogTemp, Warning, TEXT("[LumiSpark] HUD 成功加载并添加到视口！"));
			}
		}

		// 绑定当前在场角色
		if (HUDWidgetInstance)
		{
			if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
			{
				if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
				{
					HUD->BindToCharacter(Char);
				}
			}
		}
	}
}

void ALSPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	
	// 【防止异步延迟】：如果角色是在 Controller 之后才生成附着的，这里再次确保绑定
	if (IsLocalController() && HUDWidgetInstance)
	{
		if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
		{
			if (ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(InPawn))
			{
				HUD->BindToCharacter(LSChar);
			}
		}
	}
}

void ALSPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
	{
		// 1. 移动与视角
		if (IA_Move) EnhancedInputComponent->BindAction(IA_Move, ETriggerEvent::Triggered, this, &ALSPlayerController::HandleMove);
		if (IA_Look) EnhancedInputComponent->BindAction(IA_Look, ETriggerEvent::Triggered, this, &ALSPlayerController::HandleLook);
		
		// 跳跃完全释放还给 ALS 原版系统（由 DefaultInput.ini 的 JumpAction -> SpaceBar 原生事件驱动，避免增强输入拦截）
		// if (IA_Jump)
		// {
		// 	EnhancedInputComponent->BindAction(IA_Jump, ETriggerEvent::Started, this, &ALSPlayerController::HandleJumpStarted);
		// 	EnhancedInputComponent->BindAction(IA_Jump, ETriggerEvent::Completed, this, &ALSPlayerController::HandleJumpCompleted);
		// }
		if (IA_Sprint)
		{
			EnhancedInputComponent->BindAction(IA_Sprint, ETriggerEvent::Started, this, &ALSPlayerController::HandleSprintStarted);
			EnhancedInputComponent->BindAction(IA_Sprint, ETriggerEvent::Completed, this, &ALSPlayerController::HandleSprintCompleted);
		}
		if (IA_Dash) EnhancedInputComponent->BindAction(IA_Dash, ETriggerEvent::Started, this, &ALSPlayerController::HandleDash);
		if (IA_Crouch)
		{
			EnhancedInputComponent->BindAction(IA_Crouch, ETriggerEvent::Started, this, &ALSPlayerController::HandleCrouchStarted);
			EnhancedInputComponent->BindAction(IA_Crouch, ETriggerEvent::Completed, this, &ALSPlayerController::HandleCrouchCompleted);
		}
		
		//2，射击与开镜
		if (IA_Fire)
		{
			EnhancedInputComponent->BindAction(IA_Fire, ETriggerEvent::Started, this, &ALSPlayerController::HandleFireStarted);
			EnhancedInputComponent->BindAction(IA_Fire, ETriggerEvent::Completed, this, &ALSPlayerController::HandleFireCompleted);
			EnhancedInputComponent->BindAction(IA_Fire, ETriggerEvent::Canceled, this, &ALSPlayerController::HandleFireCompleted);
		}
		
		if (IA_ADS)
		{
			EnhancedInputComponent->BindAction(IA_ADS, ETriggerEvent::Started, this, &ALSPlayerController::HandleADSStarted);
			EnhancedInputComponent->BindAction(IA_ADS, ETriggerEvent::Completed, this, &ALSPlayerController::HandleADSCompleted);
			EnhancedInputComponent->BindAction(IA_ADS, ETriggerEvent::Canceled, this, &ALSPlayerController::HandleADSCompleted);
		}
		if (IA_Reload) EnhancedInputComponent->BindAction(IA_Reload, ETriggerEvent::Started, this, &ALSPlayerController::HandleReload);
		
		//3，技能，手雷与切人
		if (IA_Skill) EnhancedInputComponent->BindAction(IA_Skill, ETriggerEvent::Started, this, &ALSPlayerController::HandleSkill);
		if (IA_Burst) EnhancedInputComponent->BindAction(IA_Burst, ETriggerEvent::Started, this, &ALSPlayerController::HandleBurst);
		if (IA_ThrowGrenade)
		{
			EnhancedInputComponent->BindAction(IA_ThrowGrenade, ETriggerEvent::Started, this, &ALSPlayerController::HandleThrowGrenadeStarted);
			EnhancedInputComponent->BindAction(IA_ThrowGrenade, ETriggerEvent::Completed, this, &ALSPlayerController::HandleThrowGrenadeCompleted);
		}
		if (IA_SwitchCharacter) EnhancedInputComponent->BindAction(IA_SwitchCharacter, ETriggerEvent::Started, this, &ALSPlayerController::HandleSwitchCharacter);
		if (IA_Interact)
		{
			EnhancedInputComponent->BindAction(IA_Interact, ETriggerEvent::Started, this, &ALSPlayerController::HandleInteractStarted);
			EnhancedInputComponent->BindAction(IA_Interact, ETriggerEvent::Completed, this, &ALSPlayerController::HandleInteractCompleted);
			EnhancedInputComponent->BindAction(IA_Interact, ETriggerEvent::Canceled, this, &ALSPlayerController::HandleInteractCompleted);
		}
		if (IA_SwitchToSlot1) EnhancedInputComponent->BindAction(IA_SwitchToSlot1, ETriggerEvent::Started, this, &ALSPlayerController::HandleSwitchToSlot1);
		if (IA_SwitchToSlot2) EnhancedInputComponent->BindAction(IA_SwitchToSlot2, ETriggerEvent::Started, this, &ALSPlayerController::HandleSwitchToSlot2);
		if (IA_SwitchToSlot3) EnhancedInputComponent->BindAction(IA_SwitchToSlot3, ETriggerEvent::Started, this, &ALSPlayerController::HandleSwitchToSlot3);
		if (IA_CycleCharacter) EnhancedInputComponent->BindAction(IA_CycleCharacter, ETriggerEvent::Triggered, this, &ALSPlayerController::HandleCycleCharacter);
		if (IA_Zoom) EnhancedInputComponent->BindAction(IA_Zoom, ETriggerEvent::Triggered, this, &ALSPlayerController::HandleZoom);
	}

	// 4. 滚轮缩放与战术切枪/手雷原生绑定兜底
	if (InputComponent)
	{
		InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ALSPlayerController::HandleZoomIn);
		InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ALSPlayerController::HandleZoomOut);

		// 原生基础键位兜底绑定（保证即便 IMC 漏配也能顺畅体验切枪与手雷，E 为手雷主键并兼容 G）
		InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ALSPlayerController::HandleSwitchToSlot1);
		InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ALSPlayerController::HandleSwitchToSlot2);
		InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ALSPlayerController::HandleThrowGrenadeStarted);
		InputComponent->BindKey(EKeys::E, IE_Released, this, &ALSPlayerController::HandleThrowGrenadeCompleted);
		InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ALSPlayerController::HandleThrowGrenadeStarted);
		InputComponent->BindKey(EKeys::G, IE_Released, this, &ALSPlayerController::HandleThrowGrenadeCompleted);

		// 开发专属调试快捷键：按 [T] / [B] / 小键盘 [+] 一键在准星前方召唤测试敌人
		InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ALSPlayerController::SpawnDebugEnemy);
		InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ALSPlayerController::SpawnDebugEnemy);
		InputComponent->BindKey(EKeys::Add, IE_Pressed, this, &ALSPlayerController::SpawnDebugEnemy);

		// 独立可执行版暂停菜单热键（Esc 正式打包用，P 兼作编辑器 PIE 调试用，均需在暂停期保持响应）
		FInputKeyBinding& EscPauseBinding = InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ALSPlayerController::HandleTogglePauseKey);
		EscPauseBinding.bExecuteWhenPaused = true;
		FInputKeyBinding& PPauseBinding = InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ALSPlayerController::HandleTogglePauseKey);
		PPauseBinding.bExecuteWhenPaused = true;
	}
}

bool ALSPlayerController::IsInputActionMappedInDefaultContext(const UInputAction* Action) const
{
	if (!Action || !DefaultMappingContext)
	{
		return false;
	}

	for (const FEnhancedActionKeyMapping& Mapping : DefaultMappingContext->GetMappings())
	{
		if (Mapping.Action == Action)
		{
			return true;
		}
	}
	return false;
}

void ALSPlayerController::SwitchToGameInputMode()
{
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->ClearAllMappings();
		if (DefaultMappingContext)
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);
		}
	}
	
	FInputModeGameOnly InputMode;
	SetInputMode(InputMode);
	bShowMouseCursor = false;
}

void ALSPlayerController::SwitchToUIInputMode()
{
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		Subsystem->ClearAllMappings();
		if (UIModeMappingContext)
		{
			Subsystem->AddMappingContext(UIModeMappingContext, 1);
		}
	}
	
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
}

void ALSPlayerController::HandleMove(const FInputActionValue& Value)
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		const FVector2D MoveVector = Value.Get<FVector2D>();
		const FRotator YawRotation(0, GetControlRotation().Yaw, 0);
		const FVector Forward = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);
		
		Char->AddMovementInput(Forward, MoveVector.Y);
		Char->AddMovementInput(Right, MoveVector.X);
	}
}

void ALSPlayerController::HandleLook(const FInputActionValue& Value)
{
	const FVector2D LookVector = Value.Get<FVector2D>();
	float EffectiveBaseSens = BaseLookSensitivity;
	float EffectiveADSMult = ADSSensitivityMultiplier;
	if (const ULSGameUserSettings* UserSettings = ULSGameUserSettings::GetLSGameUserSettings())
	{
		EffectiveBaseSens *= UserSettings->GetMouseSensitivity();
		EffectiveADSMult = UserSettings->GetADSSensitivityMultiplier();
	}

	const float Sensitivity = EffectiveBaseSens * (bIsAiming ? EffectiveADSMult : 1.0f);
	
	AddYawInput(LookVector.X * Sensitivity);
	AddPitchInput(LookVector.Y * Sensitivity);
}

void ALSPlayerController::HandleJumpStarted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		Char->ALSJumpAction(true);
	}
	else
	{
		LS_SCREEN_DEBUG(-1, 2.0f, FColor::Red, TEXT("❌ [HandleJumpStarted] Pawn 不是 ALSCharacterBase！"));
		UE_LOG(LogTemp, Error, TEXT("❌ [HandleJumpStarted] Pawn 不是 ALSCharacterBase！"));
	}
}

void ALSPlayerController::HandleJumpCompleted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		Char->ALSJumpAction(false);
	}
}

void ALSPlayerController::HandleSprintStarted()
{
	// 主动冲刺时立即结束开火后举枪保持态，确保疾跑响应干脆不卡顿
	bHoldFireStance = false;
	GetWorldTimerManager().ClearTimer(FirePoseHoldTimerHandle);

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		LS_SCREEN_DEBUG(1101, 1.5f, FColor::Cyan, TEXT("🏃 [EnhancedInput] 触发了疾跑 (Sprint Started)！"));
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent()) MoveComp->StartSprint();
	}
}

void ALSPlayerController::HandleSprintCompleted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{ 
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent())
		{
			MoveComp->StopSprint();
		}
		// 关键防护：冲刺松开时重新仲裁战斗姿态，若正在开火或开镜，绝对不退出 Aiming 端枪姿态
		UpdateCombatFacing();
	}
}

void ALSPlayerController::HandleDash()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent())
		{
			MoveComp->TryDash();
		}
	}
}

void ALSPlayerController::HandleCrouchStarted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		Char->Crouch();
	}
}

void ALSPlayerController::HandleCrouchCompleted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		Char->UnCrouch();
	}
}

void ALSPlayerController::HandleZoom(const FInputActionValue& Value)
{
	const float ZoomDelta = Value.Get<float>();
	if (FMath::IsNearlyZero(ZoomDelta)) return;
	
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSCameraComponent* Cam = Char->GetCameraComponent())
		{
			Cam->AdjustCameraZoom(ZoomDelta);
		}
	}
}

void ALSPlayerController::HandleZoomIn()
{
	LS_SCREEN_DEBUG(54320, 1.0f, FColor::Yellow, TEXT("🔭 [Input] 滚轮向上，拉近视角"));
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSCameraComponent* Cam = Char->GetCameraComponent())
		{
			Cam->AdjustCameraZoom(1.0f);
		}
	}
}

void ALSPlayerController::HandleZoomOut()
{
	LS_SCREEN_DEBUG(54320, 1.0f, FColor::Yellow, TEXT("🔭 [Input] 滚轮向下，拉远视角"));
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSCameraComponent* Cam = Char->GetCameraComponent())
		{
			Cam->AdjustCameraZoom(-1.0f);
		}
	}
}

void ALSPlayerController::UpdateCombatFacing()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		const bool bIsActiveCombat = bIsAiming || bIsFiring || bHoldFireStance;
		Char->SetCombatFacing(bIsActiveCombat);
	}
}

void ALSPlayerController::HandleFirePoseHoldExpired()
{
	bHoldFireStance = false;
	UpdateCombatFacing();
}

void ALSPlayerController::HandleFireStarted()
{
	// 使用固定 Key 2000 原地刷新提示，避免全自动连射时疯狂刷屏叠行
	LS_SCREEN_DEBUG(2000, 1.0f, FColor::Yellow, TEXT("🎯 [Input] 触发了鼠标左键开火！"));
	bIsFiring = true;
	bHoldFireStance = (FirePoseHoldDuration > 0.0f);
	GetWorldTimerManager().ClearTimer(FirePoseHoldTimerHandle);

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		// 1. 开火瞬间立即打断冲刺并切入瞄准战术步态
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent())
		{
			MoveComp->StopSprint();
			MoveComp->SetAiming(true);
		}

		// 2. 可选开火瞬间角色水平朝向对齐（关闭时由 ALS 平滑旋转自然跟上，避免与 ALS TargetRotation 抢控制权）
		if (bSnapCharacterYawOnFireStart)
		{
			FRotator NewRot = Char->GetActorRotation();
			NewRot.Yaw = GetControlRotation().Yaw;
			Char->SetActorRotation(NewRot);
		}

		// 3. 激活战斗朝向锁定与 Aiming(2) 极速端枪姿态
		UpdateCombatFacing();

		// 4. 触发武器组件开火
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->StartFire();
		}
	}
}

void ALSPlayerController::HandleFireCompleted()
{
	bIsFiring = false;

	if (FirePoseHoldDuration > 0.0f)
	{
		bHoldFireStance = true;
		GetWorldTimerManager().SetTimer(FirePoseHoldTimerHandle, this, &ALSPlayerController::HandleFirePoseHoldExpired, FirePoseHoldDuration, false);
	}
	else
	{
		bHoldFireStance = false;
	}

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->StopFire();
		}

		// 停火后，若未按住右键开镜，则恢复正常腰射移动速度（举枪动作由 bHoldFireStance 维持直到超时或冲刺）
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent())
		{
			if (!bIsAiming)
			{
				MoveComp->SetAiming(false);
			}
		}

		// 停止开火后，根据是否仍处于瞄准或停火保持态动态仲裁朝向
		UpdateCombatFacing();
	}
}

void ALSPlayerController::HandleADSStarted()
{
	LS_SCREEN_DEBUG(12345, 2.0f, FColor::Green, TEXT("🔍 [Input] 触发右键瞄准 (ADS) - 进入过肩模式！"));
	if (bIsAiming) return;
	bIsAiming = true;

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSCameraComponent* Cam = Char->GetCameraComponent()) Cam->EnterADS();
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent()) MoveComp->SetAiming(true);
		UpdateCombatFacing();
	}
}

void ALSPlayerController::HandleADSCompleted()
{
	LS_SCREEN_DEBUG(12345, 2.0f, FColor::Cyan, TEXT("🔄 [Input] 释放右键，退出瞄准！"));
	if (!bIsAiming) return;
	bIsAiming = false;

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSCameraComponent* Cam = Char->GetCameraComponent()) Cam->ExitADS();
		if (ULSMovementComponent* MoveComp = Char->GetLSMovementComponent()) MoveComp->SetAiming(false);
		UpdateCombatFacing();
	}
}

void ALSPlayerController::HandleReload()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		LS_SCREEN_DEBUG(1102, 1.5f, FColor::Yellow, TEXT("🔄 [EnhancedInput] 触发了换弹 (Reload)！"));
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent()) WeaponComp->Reload();
	}
}

void ALSPlayerController::HandleSkill()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSSkillComponent* SkillComp = Char->GetSkillComponent())
		{
			if (SkillComp->CanCastSkill())
			{
				SkillComp->CastSkill();
			}
			else
			{
				//屏幕调试提示或触发 CD 未就绪音效
				LS_SCREEN_DEBUG(-1, 1.5f, FColor::Yellow, FString::Printf(TEXT("⏳ E 战技冷却中，剩余: %.1fs"), SkillComp->GetSkillCooldownRemaining()));
			}
		}
	}
}

void ALSPlayerController::HandleBurst()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
    {
        if (ULSSkillComponent* SkillComp = Char->GetSkillComponent())
        {
            if (SkillComp->CanCastBurst())
            {
                SkillComp->CastBurst();
            }
            else
            {
                LS_SCREEN_DEBUG(-1, 1.5f, FColor::Yellow, FString::Printf(TEXT("⚡ Q 能量不足: %.0f / %.0f"), SkillComp->GetCurrentEnergy(), SkillComp->GetMaxEnergy()));
            }
        }
    }
}

void ALSPlayerController::HandleThrowGrenadeStarted()
{
	if (bIsPauseMenuOpen || bHasExtracted || bIsRaidEndedForPlayer)
	{
		return;
	}

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSThrowableComponent* ThrowComp = Char->GetThrowableComponent())
		{
			ThrowComp->StartAimingThrow();
		}
	}
}

void ALSPlayerController::HandleThrowGrenadeCompleted()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSThrowableComponent* ThrowComp = Char->GetThrowableComponent())
		{
			ThrowComp->StopAimingThrow(false);
		}
	}
}

void ALSPlayerController::HandleSwitchCharacter()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->ToggleWeapon();
		}
	}
}

void ALSPlayerController::HandleSwitchToSlot1()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->EquipPrimaryWeapon();
		}
	}
}

void ALSPlayerController::HandleSwitchToSlot2()
{
	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->EquipSecondaryWeapon();
		}
	}
}

void ALSPlayerController::HandleSwitchToSlot3()
{
	// 预留战术槽位
}

void ALSPlayerController::HandleTogglePauseKey()
{
	if (bIsPauseMenuOpen)
	{
		if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
		{
			if (HUD->IsSettingsPanelOpen())
			{
				HUD->SetSettingsPanelVisible(false);
				return;
			}
		}
	}

	TogglePauseMenu();
}

void ALSPlayerController::TogglePauseMenu()
{
	SetPauseMenuOpen(!bIsPauseMenuOpen);
}

void ALSPlayerController::SetPauseMenuOpen(bool bOpen)
{
	if (!IsLocalController())
	{
		return;
	}

	// 战局已结束（撤离结算或全队团灭界面显示中）不允许再叠加打开暂停菜单
	if (bHasExtracted || bIsRaidEndedForPlayer)
	{
		bOpen = false;
	}
	else if (const ALSGameState* GS = GetWorld() ? GetWorld()->GetGameState<ALSGameState>() : nullptr)
	{
		if (GS->IsRaidEnded())
		{
			bOpen = false;
		}
	}

	if (bIsPauseMenuOpen == bOpen)
	{
		return;
	}

	bIsPauseMenuOpen = bOpen;

	if (bIsPauseMenuOpen)
	{
		// 打开暂停前强制中止开火/开镜/交互长按，避免恢复游戏时状态残留
		HandleFireCompleted();
		HandleADSCompleted();
		HandleInteractCompleted();
		if (ALSCharacterBase* LSChar = GetPawn<ALSCharacterBase>())
		{
			if (ULSThrowableComponent* ThrowComp = LSChar->GetThrowableComponent())
			{
				if (ThrowComp->IsAimingThrow())
				{
					ThrowComp->StopAimingThrow(true);
				}
			}
		}

		SetPause(true);
		SwitchToUIInputMode();
	}
	else
	{
		SetPause(false);
		SwitchToGameInputMode();
	}

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->SetPauseMenuVisible(bIsPauseMenuOpen);
	}
}

void ALSPlayerController::RestartCurrentRaid()
{
	SetPause(false);
	bIsPauseMenuOpen = false;
	bIsRaidEndedForPlayer = false;
	bHasExtracted = false;

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->SetPauseMenuVisible(false);
	}

	SwitchToGameInputMode();

	if (UWorld* World = GetWorld())
	{
		const FString LevelName = UGameplayStatics::GetCurrentLevelName(this, true);
		if (!LevelName.IsEmpty())
		{
			UGameplayStatics::OpenLevel(this, FName(*LevelName));
		}
		else
		{
			RestartLevel();
		}
	}
}

void ALSPlayerController::ReturnToMainMenu()
{
	SetPause(false);
	bIsPauseMenuOpen = false;
	bIsRaidEndedForPlayer = false;
	bHasExtracted = false;

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->SetPauseMenuVisible(false);
	}

	if (ULSGameInstance* GI = GetGameInstance<ULSGameInstance>())
	{
		GI->OpenMainMenuLevel(this);
		return;
	}

	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Maps/MainMenuMap")));
}

void ALSPlayerController::QuitGameToDesktop()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void ALSPlayerController::HandleCycleCharacter(const FInputActionValue& Value)
{
	const float AxisVal = Value.Get<float>();
	if (FMath::IsNearlyZero(AxisVal)) return;

	if (ALSCharacterBase* Char = GetPawn<ALSCharacterBase>())
	{
		if (ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			WeaponComp->ToggleWeapon();
		}
	}
}

void ALSPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	// 长按交互进度推进
	if (CurrentInteractTarget.IsValid())
	{
		AActor* Target = CurrentInteractTarget.Get();
		APawn* ControlledPawn = GetPawn();

		// 检查距离（超过 3.5 米自动中断）
		if (!ControlledPawn || FVector::Dist(ControlledPawn->GetActorLocation(), Target->GetActorLocation()) > 350.0f)
		{
			HandleInteractCompleted();
			return;
		}
		
		InteractTimer += DeltaSeconds;

		// 驱动接口进度更新
		if (ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(Target))
		{
			// 若目标在读条途中变为不可交互（例如多人抢用最后一次补给或队友已被他人拉起），立即取消读条
			if (!Interface->CanInteract(ControlledPawn))
			{
				HandleInteractCompleted();
				return;
			}

			const float SafeDuration = FMath::Max(0.01f, CurrentInteractDuration);
			const float Alpha = FMath::Clamp(InteractTimer / SafeDuration, 0.0f, 1.0f);
			Interface->OnInteractProgress(ControlledPawn, Alpha);
			
			// 同步推流给 HUD 进度条控件
			if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
			{
				HUD->UpdateInteractProgress(Alpha);
			}

			// 长按时间达标 -> 完成交互（区分主从避免 Listen Server 重复执行两次）
			if (InteractTimer >= CurrentInteractDuration)
			{
				if (HasAuthority())
				{
					Interface->OnInteractComplete(ControlledPawn);
				}
				else
				{
					Server_CompleteInteract(Target);
				}

				CurrentInteractTarget = nullptr;
				InteractTimer = 0.0f;

				// 完成后重置 HUD 进度条，并触发一次悬停提示刷新
				if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
				{
					HUD->UpdateInteractProgress(0.0f);
				}
				InteractHoverScanAccumulator = InteractHoverScanInterval;
			}
		}
	}
	else if (IsLocalController())
	{
		// 未处于长按交互时，以 10Hz 频率刷新准星悬停交互提示
		InteractHoverScanAccumulator += DeltaSeconds;
		if (InteractHoverScanAccumulator >= InteractHoverScanInterval)
		{
			InteractHoverScanAccumulator = 0.0f;
			UpdateHoverInteractPrompt();
		}
	}
}

void ALSPlayerController::HandleInteractCompleted()
{
	if (CurrentInteractTarget.IsValid())
	{
		if (ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(CurrentInteractTarget.Get()))
		{
			Interface->OnInteractCanceled(GetPawn());
		}
		CurrentInteractTarget = nullptr;
		if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
		{
			HUD->UpdateInteractProgress(0.0f);
		}
		InteractTimer = 0.0f;
		InteractHoverScanAccumulator = InteractHoverScanInterval;
	}
}

void ALSPlayerController::Server_CompleteInteract_Implementation(AActor* TargetActor)
{
	APawn* ControlledPawn = GetPawn();
	if (!TargetActor || !ControlledPawn) return;

	// 服务端校验基本交互距离，防止远距离非法触发
	if (FVector::DistSquared(ControlledPawn->GetActorLocation(), TargetActor->GetActorLocation()) > FMath::Square(600.0f))
	{
		return;
	}

	if (ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(TargetActor))
	{
		if (Interface->CanInteract(ControlledPawn))
		{
			Interface->OnInteractComplete(ControlledPawn);
		}
	}
}


void ALSPlayerController::LSAddLoot(const FString& LootType)
{
	if (!BackpackComponent) return;

	if (LootType.Equals(TEXT("Bearing"), ESearchCase::IgnoreCase))
	{
		// 材料：旧式降噪轴承（堆叠 100，单价 120）
		FLSInventoryItem Bearing = FLSInventoryItem::CreateMaterial(
			TEXT("Item_Mat_Bearing"),
			FText::FromString(TEXT("旧式降噪轴承")),
			15,
			120.0f
		);
		BackpackComponent->AddItem(Bearing);
		LS_SCREEN_DEBUG(-1, 4.0f, FColor::Cyan, TEXT("📦 拾取材料: [旧式降噪轴承] x15（可用于 Meta-Tree 加点与修枪）"));
	}
	else if (LootType.Equals(TEXT("Tape"), ESearchCase::IgnoreCase))
	{
		// 收藏品：特化加密录像带（单价 8,000）
		FLSInventoryItem Tape = FLSInventoryItem::CreateCollectible(
			TEXT("Item_Col_EncryptedTape"),
			FText::FromString(TEXT("【精密】特化加密录像带")),
			8000.0f,
			ELSExtractionRarity::Precision
		);
		BackpackComponent->AddItem(Tape);
		LS_SCREEN_DEBUG(-1, 4.0f, FColor::Yellow, TEXT("📼 摸到高价值收藏品: [特化加密录像带]！单价 8000！"));
	}
	else if (LootType.Equals(TEXT("Record"), ESearchCase::IgnoreCase))
	{
		// 顶级收藏品：绝密黄金黑胶唱片（单价 60,000，优先进安全箱）
		FLSInventoryItem Record = FLSInventoryItem::CreateCollectible(
			TEXT("Item_Col_GoldenRecord"),
			FText::FromString(TEXT("【绝密】初代黄金黑胶唱片")),
			60000.0f,
			ELSExtractionRarity::Classified
		);
		BackpackComponent->AddItem(Record, true);
		LS_SCREEN_DEBUG(-1, 5.0f, FColor::Red, TEXT("📀 摸到顶级大红收藏品: [初代黄金黑胶唱片]！价值 60000，已自动护送入安全箱！"));
	}
	else if (LootType.Equals(TEXT("Blueprint"), ESearchCase::IgnoreCase))
	{
		// 武器原型图纸（自动入安全箱）
		FLSInventoryItem Wpn = FLSInventoryItem::CreateWeaponBlueprint(
			TEXT("Item_Wpn_ArcSMG"),
			FText::FromString(TEXT("【绝密】电弧连发冲锋枪原型图纸")),
			100000.0f
		);
		BackpackComponent->AddItem(Wpn, true);
		LS_SCREEN_DEBUG(-1, 5.0f, FColor::Red, TEXT("🔫 摸到大红武器图纸！价值 100000，已锁定在安全箱中！"));
	}
	else
	{
		LS_SCREEN_DEBUG(-1, 4.0f, FColor::White, TEXT("用法: LS.AddLoot [Bearing / Tape / Record / Blueprint]"));
	}
}

void ALSPlayerController::LSUpgradeBackpack()
{
	if (!BackpackComponent) return;
	const int32 NewCap = BackpackComponent->UpgradeBackpackTier();
	LS_SCREEN_DEBUG(-1, 5.0f, FColor::Green, FString::Printf(TEXT("🎒 背包阶位晋级！新容量上限: %d 格！"), NewCap));
}

void ALSPlayerController::LSPrintBackpack()
{
	if (!BackpackComponent) return;

	const float TotalVal = BackpackComponent->CalculateTotalLootValue();
	const int32 TotalMats = BackpackComponent->GetTotalMaterialCount();

	UE_LOG(LogTemp, Warning, TEXT("================ 🎒 全队战利品背包清单 ================"));
	UE_LOG(LogTemp, Warning, TEXT("当前背包阶位: %d | 格数: %d/60 | 安全箱: %d/6"), static_cast<int32>(BackpackComponent->CurrentTier), BackpackComponent->BackpackCapacity, BackpackComponent->SecureBoxCapacity);
	UE_LOG(LogTemp, Warning, TEXT("总身价: %.0f  | 科技材料总数: %d"), TotalVal, TotalMats);

	UE_LOG(LogTemp, Warning, TEXT("--- 🛡️ 绝密安全箱 (100%% 保底) ---"));
	for (int32 i = 0; i < BackpackComponent->SecureBoxSlots.Num(); ++i)
	{
		const FLSInventoryItem& Item = BackpackComponent->SecureBoxSlots[i];
		if (Item.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("  [安全格 %d] %s x%d (估值: %.0f) [安全]"), i, *Item.DisplayName.ToString(), Item.Quantity, Item.UnitValue * Item.Quantity);
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("  [安全格 %d] (空)"), i);
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("--- 📦 普通战利品格 (死亡掉落) ---"));
	for (int32 i = 0; i < BackpackComponent->BackpackSlots.Num(); ++i)
	{
		const FLSInventoryItem& Item = BackpackComponent->BackpackSlots[i];
		if (Item.IsValid())
		{
			UE_LOG(LogTemp, Display, TEXT("  [背包格 %d] %s x%d (估值: %.0f)"), i, *Item.DisplayName.ToString(), Item.Quantity, Item.UnitValue * Item.Quantity);
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("  [背包格 %d] (空)"), i);
		}
	}
	UE_LOG(LogTemp, Warning, TEXT("======================================================"));
	
	LS_SCREEN_DEBUG(-1, 5.0f, FColor::Green, FString::Printf(TEXT("🎒 背包状态已输出！容量: %d格 | 总身价: %.0f"), BackpackComponent->BackpackCapacity, TotalVal));
}

void ALSPlayerController::LSSimulateDeath()
{
	if (!BackpackComponent) return;

	TArray<FLSInventoryItem> Dropped;
	TArray<FLSInventoryItem> Retained;

	// 模拟战死（常规遗迹 0% 保留全部掉落在现场）
	BackpackComponent->ProcessDeathDrop(0.0f, Dropped, Retained);
	LS_SCREEN_DEBUG(-1, 5.0f, FColor::Red, FString::Printf(TEXT("💀 就地战死！遗留在尸体标包: %d 件 | 🛡️ 安全箱绝对带回: %d 件"), Dropped.Num(), Retained.Num()));
	UE_LOG(LogTemp, Error, TEXT("💥 战死模拟结算：现场留下 %d 堆掉落物（生成 CorpseMarker 供跑尸）；安全箱内 %d 件物品 100%% 成功保底！"), Dropped.Num(), Retained.Num());
}

AActor* ALSPlayerController::FindBestInteractableTarget(bool bRequireCanInteract, bool bAllowUnavailablePrompt) const
{
	APawn* ControlledPawn = GetPawn();
	UWorld* World = GetWorld();
	if (!ControlledPawn || !World)
	{
		return nullptr;
	}

	FHitResult Hit;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(ControlledPawn);

	auto AcceptHitActor = [ControlledPawn, bRequireCanInteract, bAllowUnavailablePrompt](AActor* Candidate) -> bool
	{
		if (!Candidate || !Candidate->Implements<ULSInteractableInterface>())
		{
			return false;
		}
		const ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(Candidate);
		if (!Interface)
		{
			return false;
		}
		if (Interface->CanInteract(ControlledPawn))
		{
			return true;
		}
		return !bRequireCanInteract && bAllowUnavailablePrompt && !Interface->GetUnavailablePrompt(ControlledPawn).IsEmpty();
	};

	const FVector PawnLoc = ControlledPawn->GetActorLocation();
	const FVector PawnForward = ControlledPawn->GetActorForwardVector();

	// 通道 1：近身扇形球体检测（优先抓取正前方的异体刃背后处决目标）
	const FVector MeleeTraceEnd = PawnLoc + (PawnForward * 220.0f);
	if (World->SweepSingleByChannel(Hit, PawnLoc, MeleeTraceEnd, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(55.0f), QueryParams))
	{
		if (AcceptHitActor(Hit.GetActor()))
		{
			return Hit.GetActor();
		}
	}

	// 通道 2：第三人称臂长补偿后的摄像机视线检测（先跨过弹簧臂到达角色位置，再向前延伸 350cm）
	FVector CameraLoc;
	FRotator CameraRot;
	GetPlayerViewPoint(CameraLoc, CameraRot);
	const FVector CameraForward = CameraRot.Vector();
	const float CameraToPawnDist = FMath::Max(0.0f, FVector::DotProduct(PawnLoc - CameraLoc, CameraForward));
	const FVector TraceEnd = CameraLoc + (CameraForward * (CameraToPawnDist + 350.0f));
	if (World->SweepSingleByChannel(Hit, CameraLoc, TraceEnd, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(40.0f), QueryParams))
	{
		AActor* HitActor = Hit.GetActor();
		if (AcceptHitActor(HitActor) && FVector::DistSquared(PawnLoc, HitActor->GetActorLocation()) <= FMath::Square(380.0f))
		{
			return HitActor;
		}
	}

	// 通道 3：近身矮目标（如及腰补给箱）范围重叠兜底，防止站在箱旁视角略高时漏检
	TArray<FOverlapResult> Overlaps;
	const FVector OverlapCenter = PawnLoc + (PawnForward * 100.0f) - FVector(0.0f, 0.0f, 20.0f);
	if (World->OverlapMultiByChannel(Overlaps, OverlapCenter, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(180.0f), QueryParams))
	{
		AActor* BestNearby = nullptr;
		float BestDistSq = MAX_flt;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Candidate = Overlap.GetActor();
			if (!AcceptHitActor(Candidate))
			{
				continue;
			}
			const float DistSq = FVector::DistSquared(PawnLoc, Candidate->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				BestNearby = Candidate;
			}
		}
		if (BestNearby)
		{
			return BestNearby;
		}
	}

	return nullptr;
}

void ALSPlayerController::UpdateHoverInteractPrompt()
{
	ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance);
	APawn* ControlledPawn = GetPawn();
	if (!HUD)
	{
		return;
	}

	bool bNewVisible = false;
	FText NewPrompt = FText::GetEmpty();

	if (ControlledPawn)
	{
		if (AActor* TargetActor = FindBestInteractableTarget(false, true))
		{
			if (const ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(TargetActor))
			{
				NewPrompt = Interface->CanInteract(ControlledPawn)
					? Interface->GetInteractPrompt(ControlledPawn)
					: Interface->GetUnavailablePrompt(ControlledPawn);
				bNewVisible = !NewPrompt.IsEmpty();
			}
		}
	}

	if (bNewVisible != bLastInteractPromptVisible || !NewPrompt.EqualTo(LastInteractPromptText))
	{
		bLastInteractPromptVisible = bNewVisible;
		LastInteractPromptText = NewPrompt;
		HUD->UpdateInteractPrompt(bNewVisible, NewPrompt);
	}
}

void ALSPlayerController::HandleInteractStarted()
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn) return;

	AActor* TargetActor = FindBestInteractableTarget(true, false);
	if (!TargetActor)
	{
		// 若存在不可交互但带提示的目标（如备弹已满/冷却中），在屏幕和日志明确反馈原因
		if (AActor* UnavailableTarget = FindBestInteractableTarget(false, true))
		{
			if (const ILSInteractableInterface* UnavailableInterface = Cast<ILSInteractableInterface>(UnavailableTarget))
			{
				const FText Reason = UnavailableInterface->GetUnavailablePrompt(ControlledPawn);
				UE_LOG(LogTemp, Log, TEXT("[交互] 按下 [F]，目标 %s 当前不可交互: %s"), *UnavailableTarget->GetName(), *Reason.ToString());
				LS_SCREEN_DEBUG(1206, 2.0f, FColor::Yellow, FString::Printf(TEXT("⚠️ %s"), *Reason.ToString()));
			}
		}
		else
		{
			UE_LOG(LogTemp, Verbose, TEXT("[交互] 按下 [F]，周围 3.5m 内未检测到可交互对象"));
		}
		return;
	}

	// 执行交互路由
	if (ILSInteractableInterface* Interface = Cast<ILSInteractableInterface>(TargetActor))
	{
		const float Duration = Interface->GetInteractDuration(ControlledPawn);
		UE_LOG(LogTemp, Log, TEXT("[交互] 触发交互目标: %s | 时长: %.2fs | Authority: %d"),
			*TargetActor->GetName(), Duration, HasAuthority() ? 1 : 0);

		if (Duration <= 0.0f)
		{
			LS_SCREEN_DEBUG(1206, 1.8f, FColor::Cyan, FString::Printf(TEXT("⚡ [交互] 瞬发触发: %s"), *TargetActor->GetName()));
			// 单击瞬发（区分主从避免 Listen Server 重复执行两次）
			if (HasAuthority())
			{
				Interface->OnInteractComplete(ControlledPawn);
			}
			else
			{
				Server_CompleteInteract(TargetActor);
			}
			InteractHoverScanAccumulator = InteractHoverScanInterval;
		}
		else
		{
			LS_SCREEN_DEBUG(1206, 1.5f, FColor::Cyan, FString::Printf(TEXT("⏳ [交互] 开始长按读条 (%.1fs): %s"), Duration, *TargetActor->GetName()));
			// 蓄力长按（救助倒地队友、长按补给弹药）
			CurrentInteractTarget = TargetActor;
			CurrentInteractDuration = Duration;
			InteractTimer = 0.0f;
			Interface->OnInteractStart(ControlledPawn);
		}
	}
}

// ─── 控制台指令实现 ───
void ALSPlayerController::LSAddCorrosion(float Amount)
{
	if (!CorrosionComponent) return;
	CorrosionComponent->AddCorrosion(Amount);
	LS_SCREEN_DEBUG(-1, 2.5f, FColor::Yellow, FString::Printf(TEXT("🧪 [Debug] 侵蚀度已增加 %.1f -> 当前: %.1f%% (过载: %s)"), Amount, CorrosionComponent->CurrentCorrosion, CorrosionComponent->bIsOverloaded ? TEXT("是") : TEXT("否")));
}

void ALSPlayerController::LSUseInjector()
{
	if (CorrosionComponent)
	{
		CorrosionComponent->UsePurificationInjector(20.0f);
	}
}

void ALSPlayerController::LSPrintCorrosion()
{
	if (!CorrosionComponent) return;
	const float RemainTime = CorrosionComponent->BaseCorrosionRate > 0.0f 
		? (CorrosionComponent->MaxCorrosion - CorrosionComponent->CurrentCorrosion) / CorrosionComponent->BaseCorrosionRate 
		: 0.0f;
	LS_SCREEN_DEBUG(-1, 5.0f, FColor::Cyan, FString::Printf(TEXT("═══ 地脉侵蚀监控 ═══\n侵蚀度: %.1f / %.1f (%.0f%%)\n预计安全剩余时间: %.1f 秒\n过载状态: %s\n暗角强度: %.2f\n生命回复上限: %.0f%%"),
		CorrosionComponent->CurrentCorrosion, CorrosionComponent->MaxCorrosion, CorrosionComponent->GetCorrosionPercent() * 100.0f,
		RemainTime,
		CorrosionComponent->bIsOverloaded ? TEXT("🚨 过载中 (扣血+上限压制)") : TEXT("正常"),
		CorrosionComponent->GetVignetteIntensity(),
		CorrosionComponent->GetHealthRecoveryCapPercent() * 100.0f
	));
}

void ALSPlayerController::Client_OnExtractionCountdownStarted_Implementation(const FText& PointName, float Duration, int32 AliveEnemyCount, float PenaltySeconds)
{
	if (bHasExtracted)
	{
		return;
	}

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->UpdateExtractionProgress(PointName, 0.0f, Duration, AliveEnemyCount, PenaltySeconds);
	}
	LS_SCREEN_DEBUG(1101, 3.0f, FColor::Cyan,
		FString::Printf(TEXT("🚨 正在撤离 [%s] - 保持在区域内 (%.1f 秒 | 存活敌人:%d +%.1fs)..."),
			*PointName.ToString(), Duration, AliveEnemyCount, PenaltySeconds));
}

void ALSPlayerController::Client_OnExtractionCountdownProgress_Implementation(float Progress, float RemainingTime, int32 AliveEnemyCount, float PenaltySeconds)
{
	if (bHasExtracted)
	{
		return;
	}

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->UpdateExtractionProgress(FText::GetEmpty(), Progress, RemainingTime, AliveEnemyCount, PenaltySeconds);
	}
	LS_SCREEN_DEBUG(1101, 0.5f, FColor::Cyan,
		FString::Printf(TEXT("⏳ 撤离倒计时: %.1f 秒 [%.0f%%] (存活敌人:%d +%.1fs)"),
			RemainingTime, Progress * 100.0f, AliveEnemyCount, PenaltySeconds));
}

void ALSPlayerController::Client_OnExtractionCountdownCanceled_Implementation()
{
	if (bHasExtracted)
	{
		return;
	}

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->HideExtractionProgress();
	}
	LS_SCREEN_DEBUG(1101, 3.0f, FColor::Yellow, TEXT("⚠️ 离开撤离区，撤离已取消！"));
}

void ALSPlayerController::EnterExtractedState(bool bHidePawn, float HideDelay)
{
	if (!HasAuthority())
	{
		return;
	}

	bHasExtracted = true;
	CurrentInteractTarget = nullptr;
	InteractTimer = 0.0f;

	if (CorrosionComponent)
	{
		CorrosionComponent->SetExtractionSafe(true);
	}

	if (ALSCharacterBase* LSChar = GetPawn<ALSCharacterBase>())
	{
		LSChar->SetExtractedProtection(bHidePawn, HideDelay);
	}
}

void ALSPlayerController::Client_OnExtractionSuccess_Implementation(const FLSRaidReport& Report)
{
	bHasExtracted = true;
	bIsRaidEndedForPlayer = true;
	bIsPauseMenuOpen = false;
	SetPause(false);
	bIsAiming = false;
	bIsFiring = false;
	bHoldFireStance = false;
	GetWorldTimerManager().ClearTimer(FirePoseHoldTimerHandle);
	CurrentInteractTarget = nullptr;
	InteractTimer = 0.0f;

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->SetPauseMenuVisible(false);
		HUD->UpdateInteractProgress(0.0f);
		HUD->UpdateInteractPrompt(false, FText::GetEmpty());
		HUD->ShowExtractionSuccess(Report);
	}
	LS_SCREEN_DEBUG(-1, 8.0f, FColor::Green,
		FString::Printf(TEXT("🎉 撤离成功！带出物资估值: %.0f 金币 | 物品数: %d"),
			Report.TotalExtractedValue, Report.ExtractedItemCount));

	SwitchToUIInputMode();
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->DisableInput(this);
	}
}

void ALSPlayerController::Client_OnRaidWiped_Implementation()
{
	bIsRaidEndedForPlayer = true;
	bIsPauseMenuOpen = false;
	SetPause(false);
	bIsAiming = false;
	bIsFiring = false;
	bHoldFireStance = false;
	GetWorldTimerManager().ClearTimer(FirePoseHoldTimerHandle);
	CurrentInteractTarget = nullptr;
	InteractTimer = 0.0f;

	if (ULSHUDWidget* HUD = Cast<ULSHUDWidget>(HUDWidgetInstance))
	{
		HUD->SetPauseMenuVisible(false);
		HUD->UpdateInteractProgress(0.0f);
		HUD->UpdateInteractPrompt(false, FText::GetEmpty());
		HUD->NotifyRaidWiped();
	}

	SwitchToUIInputMode();
	if (APawn* ControlledPawn = GetPawn())
	{
		ControlledPawn->DisableInput(this);
	}
}

void ALSPlayerController::LSSimulateExtract(const FString& HazardStr)
{
	const float TotalVal = BackpackComponent ? BackpackComponent->CalculateTotalLootValue() : 0.0f;
	const int32 ItemCount = BackpackComponent ? (BackpackComponent->BackpackSlots.Num() + BackpackComponent->SecureBoxSlots.Num()) : 0;

	LS_SCREEN_DEBUG(-1, 6.0f, FColor::Green,
		FString::Printf(TEXT("✅ [模拟撤离] 难度: %s | 估值: %.0f | 物品格: %d"),
			*HazardStr, TotalVal, ItemCount));
}

void ALSPlayerController::SpawnDebugEnemy()
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn || !GetWorld()) return;

	FVector CameraLoc;
	FRotator CameraRot;
	GetPlayerViewPoint(CameraLoc, CameraRot);

	const FVector ForwardDir = CameraRot.Vector();
	const FVector TraceStart = CameraLoc;
	const FVector TraceEnd = CameraLoc + (ForwardDir * 1200.0f);

	FHitResult HitResult;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(ControlledPawn);

	FVector SpawnLoc = ControlledPawn->GetActorLocation() + (ControlledPawn->GetActorForwardVector() * 500.0f);

	// 1. 射线打地面，确保精准踩在地面上不浮空不卡地
	if (GetWorld()->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, ECC_Visibility, Params))
	{
		SpawnLoc = HitResult.ImpactPoint + FVector(0.0f, 0.0f, 95.0f);
	}
	else
	{
		// 备用垂直下打探测
		FVector AirLoc = ControlledPawn->GetActorLocation() + (ControlledPawn->GetActorForwardVector() * 600.0f) + FVector(0.f, 0.f, 100.f);
		if (GetWorld()->LineTraceSingleByChannel(HitResult, AirLoc, AirLoc - FVector(0.f, 0.f, 500.f), ECC_Visibility, Params))
		{
			SpawnLoc = HitResult.ImpactPoint + FVector(0.0f, 0.0f, 95.0f);
		}
	}

	// 2. 旋转朝向：让怪物面向玩家
	FRotator SpawnRot = (ControlledPawn->GetActorLocation() - SpawnLoc).Rotation();
	SpawnRot.Pitch = 0.0f;
	SpawnRot.Roll = 0.0f;

	// 3. 动态加载 BP_Enemy 蓝图类（带动画蓝图与完整战斗属性）
	UClass* EnemyClassToSpawn = DebugEnemyClass;
	if (!EnemyClassToSpawn)
	{
		EnemyClassToSpawn = LoadClass<ALSEnemyBase>(nullptr, TEXT("/Game/Enemes/BP_Enemy.BP_Enemy_C"));
		if (!EnemyClassToSpawn)
		{
			EnemyClassToSpawn = ALSEnemyBase::StaticClass();
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	if (ALSEnemyBase* NewEnemy = GetWorld()->SpawnActor<ALSEnemyBase>(EnemyClassToSpawn, SpawnLoc, SpawnRot, SpawnParams))
	{
		NewEnemy->SpawnDefaultController();
		LS_SCREEN_DEBUG(2005, 2.5f, FColor::Green,
			FString::Printf(TEXT("🤖 [调试] 成功在准星前方地面召唤测试敌人！按 [T] / [B] 或 [小键盘+] 可反复刷怪")));
	}
}
