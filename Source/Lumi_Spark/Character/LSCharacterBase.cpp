#include "LSCharacterBase.h"
#include "Core/LSDebugHelpers.h"
#include "Character/LSCameraComponent.h"
#include "Character/LSMovementComponent.h"
#include "Character/LSSkillComponent.h"
#include "Character/LSHealthComponent.h"
#include "Character/LSStaminaComponent.h"
#include "Character/LSEnergyComponent.h"
#include "Core/LSPlayerController.h"
#include "Core/Lumi_SparkGameMode.h"
#include "Weapon/LSWeaponBase.h"
#include "Weapon/LSWeaponComponent.h"
#include "Element/LSElementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/SpringArmComponent.h"
#include "TimerManager.h"
#include "Weapon/LSThrowableComponent.h"
#include "Combat/LSShieldComponent.h"
#include "Camera/CameraShakeBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"

#define LS_DLL_BUILD_TIMESTAMP TEXT(__DATE__ " " __TIME__)

namespace
{
	static void SetALSPropertyByteOrEnum(UObject* Target, FName PropName, uint8 Value)
	{
		if (!Target) return;
		if (FProperty* Prop = Target->GetClass()->FindPropertyByName(PropName))
		{
			if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
			{
				if (FNumericProperty* Underlying = EnumProp->GetUnderlyingProperty())
				{
					void* ValuePtr = EnumProp->ContainerPtrToValuePtr<void>(Target);
					Underlying->SetIntPropertyValue(ValuePtr, static_cast<int64>(Value));
					UE_LOG(LogTemp, Log, TEXT("[SetALSProperty] SUCCESS: %s.%s = %d (FEnumProperty)"), *Target->GetName(), *PropName.ToString(), Value);
					return;
				}
			}
			else if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
			{
				ByteProp->SetPropertyValue_InContainer(Target, Value);
				UE_LOG(LogTemp, Log, TEXT("[SetALSProperty] SUCCESS: %s.%s = %d (FByteProperty)"), *Target->GetName(), *PropName.ToString(), Value);
				return;
			}
			UE_LOG(LogTemp, Warning, TEXT("[SetALSProperty] FAIL: %s.%s 找到但既非 Enum 也非 Byte!"), *Target->GetName(), *PropName.ToString());
		}
		else
		{
			UE_LOG(LogTemp, Warning, TEXT("[SetALSProperty] NOT FOUND: %s 上未找到名为 %s 的属性!"), *Target->GetName(), *PropName.ToString());
		}
	}

	static uint8 GetALSPropertyByteOrEnum(const UObject* Target, FName PropName)
	{
		if (!Target) return 255;
		if (FProperty* Prop = Target->GetClass()->FindPropertyByName(PropName))
		{
			if (FEnumProperty* EnumProp = CastField<FEnumProperty>(Prop))
			{
				if (FNumericProperty* Underlying = EnumProp->GetUnderlyingProperty())
				{
					const void* ValuePtr = EnumProp->ContainerPtrToValuePtr<void>(Target);
					return static_cast<uint8>(Underlying->GetSignedIntPropertyValue(ValuePtr));
				}
			}
			else if (FByteProperty* ByteProp = CastField<FByteProperty>(Prop))
			{
				return ByteProp->GetPropertyValue_InContainer(Target);
			}
		}
		return 255;
	}

	static void SetALSPropertyInt(UObject* Target, FName PropName, int32 Value)
	{
		if (!Target) return;
		if (FProperty* Prop = Target->GetClass()->FindPropertyByName(PropName))
		{
			if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
			{
				IntProp->SetPropertyValue_InContainer(Target, Value);
				UE_LOG(LogTemp, Log, TEXT("[SetALSPropertyInt] SUCCESS: %s.%s = %d (FIntProperty)"), *Target->GetName(), *PropName.ToString(), Value);
				return;
			}
			else if (FNumericProperty* NumProp = CastField<FNumericProperty>(Prop))
			{
				void* ValuePtr = NumProp->ContainerPtrToValuePtr<void>(Target);
				NumProp->SetIntPropertyValue(ValuePtr, static_cast<int64>(Value));
				UE_LOG(LogTemp, Log, TEXT("[SetALSPropertyInt] SUCCESS: %s.%s = %d (FNumericProperty)"), *Target->GetName(), *PropName.ToString(), Value);
				return;
			}
		}
	}

	static int32 GetALSPropertyInt(const UObject* Target, FName PropName)
	{
		if (!Target) return -1;
		if (FProperty* Prop = Target->GetClass()->FindPropertyByName(PropName))
		{
			if (FIntProperty* IntProp = CastField<FIntProperty>(Prop))
			{
				return IntProp->GetPropertyValue_InContainer(Target);
			}
			else if (FNumericProperty* NumProp = CastField<FNumericProperty>(Prop))
			{
				const void* ValuePtr = NumProp->ContainerPtrToValuePtr<void>(Target);
				return static_cast<int32>(NumProp->GetSignedIntPropertyValue(ValuePtr));
			}
		}
		return -1;
	}
}

ALSCharacterBase::ALSCharacterBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<ULSMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	// 解绑角色与镜头朝向：平时镜头自由旋转，不强行随鼠标转向
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// 弹簧臂组件装配（驱动第三人称与过肩瞄准臂长及偏移）
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetCapsuleComponent());
	CameraBoom->TargetArmLength = 300.0f;
	CameraBoom->bUsePawnControlRotation = true; // 随 Controller 旋转
	CameraBoom->bDoCollisionTest = true;
	CameraBoom->SocketOffset = FVector(0.0f, 50.0f, 65.0f); // 默认右肩偏移
	CameraBoom->bEnableCameraLag = false;
	CameraBoom->CameraLagSpeed = 14.0f;
	CameraBoom->CameraLagMaxDistance = 80.0f;

	// 摄像机挂载至弹簧臂末端 Socket
	CameraComponent = CreateDefaultSubobject<ULSCameraComponent>(TEXT("LSCameraComp"));
	CameraComponent->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	CameraComponent->bUsePawnControlRotation = false; // 自身不自转，随弹簧臂
	CameraComponent->SpringArm = CameraBoom;
	

	// 玩法业务组件
	WeaponComponent = CreateDefaultSubobject<ULSWeaponComponent>(TEXT("LSWeaponComp"));
	ElementComponent = CreateDefaultSubobject<ULSElementComponent>(TEXT("LSElementComp"));
	SkillComponent = CreateDefaultSubobject<ULSSkillComponent>(TEXT("LSSkillComp"));

	// 独立资源组件装配
	HealthComponent = CreateDefaultSubobject<ULSHealthComponent>(TEXT("LSHealthComp"));
	StaminaComponent = CreateDefaultSubobject<ULSStaminaComponent>(TEXT("LSStaminaComp"));
	EnergyComponent = CreateDefaultSubobject<ULSEnergyComponent>(TEXT("LSEnergyComp"));
	ThrowableComponent = CreateDefaultSubobject<ULSThrowableComponent>(TEXT("ThrowableComponent"));

	// 战术射击模式默认启用
	bAlwaysOrientToControlRotation = true;
}

void ALSCharacterBase::SetCombatFacing(bool bEnable)
{
	bIsCombatFacingActive = bEnable;

	if (bAlwaysOrientToControlRotation)
	{
		bUseControllerRotationYaw = false;
		if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			MoveComp->bOrientRotationToMovement = false;
			MoveComp->bUseControllerDesiredRotation = false;
		}
		// 战术射击模式：瞄准/开火进入模式 2 (Aiming 端枪抵肩)；平时走动保持模式 1 (LookingDirection 战术巡逻横移，正对准星上半身稳定)
		SetALSRotationMode(bEnable ? 2 : 1);
		return;
	}

	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		// 自由冒险模式：战斗时锁定准星横移，非战斗时允许角色面向移动方向自由走跑
		MoveComp->bOrientRotationToMovement = !bEnable;
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->RotationRate = FRotator(0.0f, 720.0f, 0.0f);
	}

	// 自由冒险模式下：战斗为 2 (Aiming)，平时恢复 0 (VelocityDirection)
	SetALSRotationMode(bEnable ? 2 : 0);
}

void ALSCharacterBase::SetALSRotationMode(uint8 InRotationMode)
{
	bIsCombatFacingActive = (InRotationMode == 2);

	// 1. 直接同步反射属性，确保 ALS 蓝图内部变量立即响应
	SetALSPropertyByteOrEnum(this, FName("RotationMode"), InRotationMode);
	SetALSPropertyByteOrEnum(this, FName("DesiredRotationMode"), InRotationMode);

	// 2. 派发 ALS 原生蓝图接口事件驱动状态机与动画过渡
	static const FName FuncName(TEXT("BPI_Set_RotationMode"));
	if (UFunction* Func = FindFunction(FuncName))
	{
		struct FParams
		{
			uint8 NewRotationMode;
		} Params;
		Params.NewRotationMode = InRotationMode;
		ProcessEvent(Func, &Params);
	}
}

void ALSCharacterBase::SetALSDesiredGait(uint8 InGait)
{
	// 1. 同步反射属性 DesiredGait 与 SprintHeld (InGait == 2 代表冲刺)
	SetALSPropertyByteOrEnum(this, FName("DesiredGait"), InGait);
	if (FBoolProperty* SprintProp = CastField<FBoolProperty>(GetClass()->FindPropertyByName(FName("SprintHeld"))))
	{
		SprintProp->SetPropertyValue_InContainer(this, InGait == 2);
	}

	// 2. 派发 ALS 原生蓝图接口 BPI_Set_Gait 事件驱动状态机与动画过渡
	static const FName FuncName(TEXT("BPI_Set_Gait"));
	if (UFunction* Func = FindFunction(FuncName))
	{
		struct FParams
		{
			uint8 NewGait;
		} Params;
		Params.NewGait = InGait;
		ProcessEvent(Func, &Params);
	}
}

void ALSCharacterBase::SetALSOverlayState(uint8 InOverlayState)
{
	UE_LOG(LogTemp, Warning, TEXT("🎯 [SetALSOverlayState] 收到调用，修改 OverlayState: %d -> %d"),
		GetALSPropertyByteOrEnum(this, FName("OverlayState")), InOverlayState);
	if (GEngine && LSDebug::IsScreenDebugEnabled())
	{
		GEngine->AddOnScreenDebugMessage(-1, 4.0f, FColor::Orange,
			FString::Printf(TEXT("🎯 [SetALSOverlayState] 修改 OverlayState 为 %d"), InOverlayState));
	}
	// 1. 设置 Character 自身的 OverlayState 反射变量
	SetALSPropertyByteOrEnum(this, FName("OverlayState"), InOverlayState);

	// 2. 同步设置 AnimInstance (ALS_AnimBP) 上的 OverlayState 变量
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
		{
			SetALSPropertyByteOrEnum(AnimInst, FName("OverlayState"), InOverlayState);
		}
	}

	// 3. 派发 ALS 原生蓝图接口 BPI_Set_OverlayState
	static const FName FuncName(TEXT("BPI_Set_OverlayState"));
	if (UFunction* Func = FindFunction(FuncName))
	{
		struct FParams
		{
			uint8 NewOverlayState;
		} Params;
		Params.NewOverlayState = InOverlayState;
		ProcessEvent(Func, &Params);
	}
}

void ALSCharacterBase::SetALSOverlayOverrideState(int32 InOverrideState)
{
	// 1. 同步 Character 自身的反射属性
	SetALSPropertyInt(this, FName("OverlayOverrideState"), InOverrideState);

	static const FName FuncName(TEXT("BPI_SetOverlayOverrideState"));
	if (UFunction* CharFunc = FindFunction(FuncName))
	{
		struct FParams
		{
			int32 State;
		} Params;
		Params.State = InOverrideState;
		ProcessEvent(CharFunc, &Params);
	}

	// 2. 同步 AnimInstance (ALS_AnimBP) 上的 OverlayOverrideState 并触发动画接口事件
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
		{
			SetALSPropertyInt(AnimInst, FName("OverlayOverrideState"), InOverrideState);

			if (UFunction* AnimFunc = AnimInst->FindFunction(FuncName))
			{
				struct FParams
				{
					int32 State;
				} Params;
				Params.State = InOverrideState;
				AnimInst->ProcessEvent(AnimFunc, &Params);
				UE_LOG(LogTemp, Log, TEXT("🎯 [SetALSOverlayOverrideState] 成功派发 BPI_SetOverlayOverrideState(%d) 至 %s"),
					InOverrideState, *AnimInst->GetName());
			}
		}
	}
}

void ALSCharacterBase::ALSJumpAction(bool bPressed)
{
	// 屏幕与日志调试输出，毫秒级验证按键到达与 Pawn 类型
	LS_SCREEN_DEBUG(8841, 2.0f, bPressed ? FColor::Cyan : FColor::Silver,
		FString::Printf(TEXT("🦘 [ALSJumpAction] bPressed=%d | Pawn=%s"), bPressed, *GetName()));
	UE_LOG(LogTemp, Warning, TEXT("🦘 [ALSJumpAction] bPressed=%d | Pawn=%s"), bPressed, *GetName());

	// 1. 优先尝试派发蓝图中的 ALS_JumpAction(bool bPressed) 自定义事件
	static const FName FuncName(TEXT("ALS_JumpAction"));
	if (UFunction* Func = FindFunction(FuncName))
	{
		LS_SCREEN_DEBUG(8842, 2.0f, FColor::Green,
			FString::Printf(TEXT("✅ 命中蓝图 ALS_JumpAction，已派发 ProcessEvent！")));
		UE_LOG(LogTemp, Warning, TEXT("✅ 命中蓝图 ALS_JumpAction，已派发 ProcessEvent！"));

		struct { bool bInPressed; } Params{ bPressed };
		ProcessEvent(Func, &Params);
		return;
	}

	LS_SCREEN_DEBUG(8842, 2.0f, FColor::Red,
		FString::Printf(TEXT("❌ 未找到蓝图 ALS_JumpAction！执行保底 Jump()")));
	UE_LOG(LogTemp, Warning, TEXT("❌ 未找到蓝图 ALS_JumpAction！执行保底 Jump()"));

	// 2. 兼容模式：检查是否有老版 JumpAction 无参事件
	if (bPressed)
	{
		static const FName LegacyFuncName(TEXT("JumpAction"));
		if (UFunction* Func = FindFunction(LegacyFuncName))
		{
			ProcessEvent(Func, nullptr);
			return;
		}
		Jump();
	}
	else
	{
		StopJumping();
	}
}

void ALSCharacterBase::AddSpineRecoilKick(float Multiplier)
{
	if (Multiplier <= 0.0f)
	{
		return;
	}

	// 1. 真实枪械后坐力解算：
	// Pitch (向上仰角受力) + 微量 Yaw (微弱随机左右偏摆) + Roll (微弱侧倾)
	const float PitchKick = RecoilSpinePitch * Multiplier;
	const float YawKick = FMath::FRandRange(-RecoilSpineYaw, RecoilSpineYaw) * Multiplier;
	const float RollKick = FMath::FRandRange(-RecoilSpineRoll, RecoilSpineRoll) * Multiplier;
	const float BackKick = RecoilSpineBack * Multiplier;

	SpineRecoilRotation.Pitch = FMath::Clamp(SpineRecoilRotation.Pitch + PitchKick, -MaxRecoilSpinePitch, MaxRecoilSpinePitch);
	SpineRecoilRotation.Yaw = FMath::Clamp(SpineRecoilRotation.Yaw + YawKick, -1.5f, 1.5f);
	SpineRecoilRotation.Roll = FMath::Clamp(SpineRecoilRotation.Roll + RollKick, -1.0f, 1.0f);

	// 2. 躯干向后抵肩受力位移 (Location.X 微退)
	SpineRecoilLocation.X = FMath::Clamp(SpineRecoilLocation.X - BackKick, -MaxRecoilSpineBack, 0.0f);

	// 屏幕调试提示：实时监测开火冲量触发
	if (IsLocallyControlled())
	{
		LS_SCREEN_DEBUG(8877, 0.4f, FColor::Yellow,
			FString::Printf(TEXT("💥 [后坐冲量爆发] 仰角=%.1f° | 偏摆=%.1f°"), SpineRecoilRotation.Pitch, SpineRecoilRotation.Yaw));
	}
}

void ALSCharacterBase::BeginPlay()
{
	Super::BeginPlay();

	// 战术射击游戏：初始化即进入战术朝向模式（平时 LookingDirection(1) 巡逻横移，开火/瞄准 Aiming(2) 抵肩瞄准）
	bAlwaysOrientToControlRotation = true;
	SetCombatFacing(false);
	SetALSDesiredGait(0); // 核心修复：出生直接锁定为 Gait 0（战术持枪慢步），彻底消除 Gait 1 奔跑甩枪动画！

	// 🔍 [Debug 监测] 打印出生时蓝图读取到的初始状态
	const uint8 InitOverlay = GetALSPropertyByteOrEnum(this, FName("OverlayState"));
	const uint8 InitRotMode = GetALSPropertyByteOrEnum(this, FName("RotationMode"));
	const uint8 InitGait = GetALSPropertyByteOrEnum(this, FName("DesiredGait"));
	UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	const uint8 AnimOverlay = AnimInst ? GetALSPropertyByteOrEnum(AnimInst, FName("OverlayState")) : 255;
	const int32 AnimOverride = AnimInst ? GetALSPropertyInt(AnimInst, FName("OverlayOverrideState")) : -1;
	const FString AnimClassName = AnimInst ? AnimInst->GetClass()->GetName() : TEXT("None");

	// 记录会话日志与 DLL 构建版本
	const FString FullLogPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir() / TEXT("Lumi_Spark.log"));
	const FString SessionDir = FPaths::ProjectSavedDir() / TEXT("SessionLogs");
	IFileManager::Get().MakeDirectory(*SessionDir, true);
	const FString TimeStr = FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M:%S"));
	const FString FileTimeStr = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	const FString SessionInfo = FString::Printf(TEXT("========================================\n"
		"会话启动时间: %s\n"
		"DLL 构建时间: %s\n"
		"引擎日志路径: %s\n"
		"角色: %s | 初始步态: %d | 旋转模式: %d\n"
		"========================================\n"),
		*TimeStr, LS_DLL_BUILD_TIMESTAMP, *FullLogPath, *GetName(), InitGait, InitRotMode);
	FFileHelper::SaveStringToFile(SessionInfo, *(SessionDir / TEXT("Latest_Session.txt")));
	FFileHelper::SaveStringToFile(SessionInfo, *(SessionDir / FString::Printf(TEXT("Session_%s.txt"), *FileTimeStr)));

	UE_LOG(LogTemp, Warning, TEXT("================ [ALS 出生雷达] ================"));
	UE_LOG(LogTemp, Warning, TEXT("📦 [DLL 构建版本] %s"), LS_DLL_BUILD_TIMESTAMP);
	UE_LOG(LogTemp, Warning, TEXT("📁 [日志文件路径] %s"), *FullLogPath);
	UE_LOG(LogTemp, Warning, TEXT("角色: %s | 初始 OverlayState: %d | RotationMode: %d | DesiredGait: %d"), *GetName(), InitOverlay, InitRotMode, InitGait);
	UE_LOG(LogTemp, Warning, TEXT("动画蓝图: %s | 初始 Anim_OverlayState: %d | OverrideState: %d"), *AnimClassName, AnimOverlay, AnimOverride);
	UE_LOG(LogTemp, Warning, TEXT("================================================"));

	if (GEngine && IsLocallyControlled() && LSDebug::IsScreenDebugEnabled())
	{
		GEngine->AddOnScreenDebugMessage(9997, 15.0f, FColor::Emerald,
			FString::Printf(TEXT("📦 [DLL 构建版本] %s"), LS_DLL_BUILD_TIMESTAMP));
		GEngine->AddOnScreenDebugMessage(9996, 12.0f, FColor::Green,
			FString::Printf(TEXT("📁 [当前日志] %s"), *FullLogPath));
		GEngine->AddOnScreenDebugMessage(-1, 8.0f, FColor::Yellow,
			FString::Printf(TEXT("🌟 [出生状态] 角色Overlay: %d | 动画Overlay: %d | 手臂锁定Override: %d | 旋转模式: %d"),
				InitOverlay, AnimOverlay, AnimOverride, InitRotMode));
	}

	// 监听生命组件的死亡事件驱动小队顺切或倒地
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &ALSCharacterBase::HandleHealthComponentDeath);
	}
}

void ALSCharacterBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitFlashTimerHandle);
		World->GetTimerManager().ClearTimer(BleedoutTimerHandle);
		World->GetTimerManager().ClearTimer(ExtractedHideTimerHandle);
	}
	StopHitFlash();

	Super::EndPlay(EndPlayReason);
}

void ALSCharacterBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// 平滑弹性回正躯干脊椎开火后坐力抖动（与武器回正速率 RecoilRecoverySpeed 严格对齐）
	SpineRecoilRotation = FMath::RInterpTo(SpineRecoilRotation, FRotator::ZeroRotator, DeltaTime, RecoilSpineRecoverySpeed);
	SpineRecoilLocation = FMath::VInterpTo(SpineRecoilLocation, FVector::ZeroVector, DeltaTime, RecoilSpineRecoverySpeed);

	// 实时在屏幕左上角打印 ALS 状态监测雷达（仅在开启 LS.ShowScreenDebug 1 时运行，录屏默认零开销关闭）
	if (GEngine && IsLocallyControlled() && LSDebug::IsScreenDebugEnabled())
	{
		const uint8 CharOverlay = GetALSPropertyByteOrEnum(this, FName("OverlayState"));
		const uint8 CharRotMode = GetALSPropertyByteOrEnum(this, FName("RotationMode"));
		const uint8 CharGait = GetALSPropertyByteOrEnum(this, FName("DesiredGait"));
		
		UAnimInstance* AnimInst = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
		const uint8 AnimOverlay = AnimInst ? GetALSPropertyByteOrEnum(AnimInst, FName("OverlayState")) : 255;
		const int32 AnimOverride = AnimInst ? GetALSPropertyInt(AnimInst, FName("OverlayOverrideState")) : -1;
		const FString AnimClassName = AnimInst ? AnimInst->GetClass()->GetName() : TEXT("None");

		GEngine->AddOnScreenDebugMessage(9999, 0.0f, FColor::Cyan,
			FString::Printf(TEXT("📊 [雷达|DLL:%s] Overlay=%d | 锁臂=%d | 旋转=%d | 步态Gait=%d"),
				LS_DLL_BUILD_TIMESTAMP, CharOverlay, AnimOverride, CharRotMode, CharGait));
	}
}

void ALSCharacterBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALSCharacterBase, bIsDowned);
	DOREPLIFETIME(ALSCharacterBase, bIsExtracted);
	DOREPLIFETIME(ALSCharacterBase, bHideOnExtraction);
}

bool ALSCharacterBase::IsDead() const
{
	return HealthComponent ? HealthComponent->IsDead() : false;
}

float ALSCharacterBase::TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || IsDead() || IsExtracted() || HasMatchingGameplayTag(LSTags::TAG_State_Invincible))
	{
		return 0.0f;
	}

	// 1. 无敌帧拦截（闪避时彻底免伤，不打扰生命与护盾）
	if (ULSMovementComponent* MoveComp = GetLSMovementComponent())
	{
		if (MoveComp->IsInvincible())
		{
			return 0.0f;
		}
	}

	// 2. 权威扣血交由生命组件独占计算（内部联动复合护盾）
	if (HealthComponent)
	{
		const float PreHealth = HealthComponent->GetCurrentHealth();
		ULSShieldComponent* ShieldComp = FindComponentByClass<ULSShieldComponent>();
		const float PreShield = ShieldComp ? ShieldComp->GetTotalCurrentShield() : 0.0f;

		const float AppliedDamage = HealthComponent->TakeDamage(DamageAmount, FGameplayTag(), DamageCauser, EventInstigator);

		const float ActualHPLoss = FMath::Max(0.0f, PreHealth - HealthComponent->GetCurrentHealth());
		const float PostShield = ShieldComp ? ShieldComp->GetTotalCurrentShield() : 0.0f;
		const float ShieldDamage = FMath::Max(0.0f, PreShield - PostShield);

		if (ActualHPLoss > 0.0f || ShieldDamage > 0.0f)
		{
			AActor* OriginActor = DamageCauser ? DamageCauser : (EventInstigator ? EventInstigator->GetPawn() : nullptr);
			const bool bHasOrigin = (OriginActor != nullptr && OriginActor != this);
			const FVector OriginLoc = bHasOrigin ? OriginActor->GetActorLocation() : GetActorLocation();

			const bool bShieldOnly = (ActualHPLoss <= KINDA_SMALL_NUMBER && ShieldDamage > 0.0f);
			const float MaxHP = FMath::Max(1.0f, HealthComponent->GetMaxHealth());
			const float EffectiveHitAmount = FMath::Max(ActualHPLoss, ShieldDamage);
			const float Intensity = FMath::Clamp(EffectiveHitAmount / (MaxHP * 0.18f), 0.35f, 1.0f);

			MulticastPlayHitFeedback(OriginLoc, bHasOrigin, bShieldOnly, Intensity);
		}

		return AppliedDamage;
	}

	return 0.0f;
}

void ALSCharacterBase::HandleHealthComponentDeath()
{
	Die(nullptr);
}

void ALSCharacterBase::SetExtractedProtection(bool bHideMesh, float HideDelay)
{
	if (!HasAuthority() || bIsExtracted)
	{
		return;
	}

	bIsExtracted = true;
	bHideOnExtraction = bHideMesh;
	SetCanBeDamaged(false);
	ApplyExtractedProtectionEffects(HideDelay);
}

void ALSCharacterBase::OnRep_IsExtracted()
{
	if (bIsExtracted)
	{
		SetCanBeDamaged(false);
		ApplyExtractedProtectionEffects(0.0f);
	}
}

void ALSCharacterBase::ApplyExtractedProtectionEffects(float HideDelay)
{
	ActiveGameplayTags.AddTag(LSTags::TAG_State_Invincible);
	ActiveGameplayTags.AddTag(LSTags::TAG_State_Extracted);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedoutTimerHandle);
		World->GetTimerManager().ClearTimer(HitFlashTimerHandle);
	}
	StopHitFlash();

	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
	}
	if (ThrowableComponent && ThrowableComponent->IsAimingThrow())
	{
		ThrowableComponent->StopAimingThrow(true);
	}
	if (ULSMovementComponent* MoveComp = GetLSMovementComponent())
	{
		MoveComp->StopSprint();
		MoveComp->SetAiming(false);
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
	}
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	}

	if (bHideOnExtraction)
	{
		if (HideDelay > KINDA_SMALL_NUMBER && GetWorld())
		{
			GetWorld()->GetTimerManager().SetTimer(
				ExtractedHideTimerHandle,
				this,
				&ALSCharacterBase::HideExtractedCharacterVisuals,
				HideDelay,
				false);
		}
		else
		{
			HideExtractedCharacterVisuals();
		}
	}
}

void ALSCharacterBase::HideExtractedCharacterVisuals()
{
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetHiddenInGame(true, true);
	}
	if (WeaponComponent)
	{
		if (ALSWeaponBase* Primary = WeaponComponent->GetPrimaryWeapon())
		{
			Primary->SetActorHiddenInGame(true);
		}
		if (ALSWeaponBase* Secondary = WeaponComponent->GetSecondaryWeapon())
		{
			Secondary->SetActorHiddenInGame(true);
		}
		if (ALSWeaponBase* Current = WeaponComponent->GetCurrentWeapon())
		{
			Current->SetActorHiddenInGame(true);
		}
	}
}

void ALSCharacterBase::Die(AActor* Killer)
{
	// 已撤离玩家受无敌退场保护，绝不再触发死亡与团灭流程
	if (IsExtracted() || ActiveGameplayTags.HasTag(LSTags::TAG_State_Dead))
	{
		return;
	}

	ActiveGameplayTags.AddTag(LSTags::TAG_State_Dead);
	ActiveGameplayTags.RemoveTag(LSTags::TAG_State_Downed);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedoutTimerHandle);
		World->GetTimerManager().ClearTimer(HitFlashTimerHandle);
	}
	StopHitFlash();

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
	}
	if (ThrowableComponent && ThrowableComponent->IsAimingThrow())
	{
		ThrowableComponent->StopAimingThrow(true);
	}
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
	}

	if (HasAuthority())
	{
		if (ALumi_SparkGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ALumi_SparkGameMode>() : nullptr)
		{
			GM->CheckRaidWipeCondition();
		}
	}
}

void ALSCharacterBase::Revive(AActor* Reviver, float RestoredHealthPercent)
{
	bIsDowned = false;
	BleedoutRemainingTimer = 0.0f;
	ActiveGameplayTags.RemoveTag(LSTags::TAG_State_Downed);
	ActiveGameplayTags.RemoveTag(LSTags::TAG_State_Dead);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BleedoutTimerHandle);
		World->GetTimerManager().ClearTimer(HitFlashTimerHandle);
	}
	StopHitFlash();

	if (HealthComponent)
	{
		HealthComponent->SetDead(false);
		HealthComponent->Heal(HealthComponent->GetMaxHealth() * RestoredHealthPercent);
	}

	if (ULSMovementComponent* MoveComp = GetLSMovementComponent())
	{
		MoveComp->MaxWalkSpeed = MoveComp->WalkSpeed;
	}
}

void ALSCharacterBase::EnterDownedState(AActor* Killer)
{
	if (IsExtracted() || IsDead() || bIsDowned)
	{
		return;
	}

	bIsDowned = true;
	BleedoutRemainingTimer = DownedBleedoutMaxTime;
	ActiveGameplayTags.AddTag(LSTags::TAG_State_Downed);

	if (WeaponComponent)
	{
		WeaponComponent->StopFire();
	}

	if (ULSMovementComponent* MoveComp = GetLSMovementComponent())
	{
		MoveComp->MaxWalkSpeed = DownedWalkSpeed;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(BleedoutTimerHandle, this, &ALSCharacterBase::HandleBleedoutTick, 1.0f, true);
	}

	if (HasAuthority())
	{
		if (ALumi_SparkGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ALumi_SparkGameMode>() : nullptr)
		{
			GM->CheckRaidWipeCondition();
		}
	}
}

void ALSCharacterBase::HandleBleedoutTick()
{
	BleedoutRemainingTimer -= 1.0f;
	if (BleedoutRemainingTimer <= 0.0f)
	{
		Die(nullptr);
	}
}

void ALSCharacterBase::OnRep_IsDowned()
{
	if (ULSMovementComponent* MoveComp = GetLSMovementComponent())
	{
		MoveComp->MaxWalkSpeed = bIsDowned ? DownedWalkSpeed : MoveComp->WalkSpeed;
	}
}

bool ALSCharacterBase::CanInteract(AActor* Interactor) const
{
	return bIsDowned && !IsDead() && !IsExtracted();
}

FText ALSCharacterBase::GetInteractPrompt(AActor* Interactor) const
{
	return FText::FromString(TEXT("长按 [F] 救起队友"));
}

float ALSCharacterBase::GetInteractDuration(AActor* Interactor) const
{
	return 3.0f;
}

void ALSCharacterBase::OnInteractComplete(AActor* Interactor)
{
	Revive(Interactor, 0.5f);
}

void ALSCharacterBase::MulticastPlayHitFeedback_Implementation(FVector DamageOrigin, bool bHasDamageOrigin, bool bShieldAbsorbedOnly, float Intensity)
{
	if (GetNetMode() == NM_DedicatedServer || IsExtracted())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float ClampedIntensity = FMath::Clamp(Intensity, 0.2f, 1.0f);
	const double Now = World->GetTimeSeconds();
	const bool bCooldownReady = (Now - LastHitFeedbackTime) >= FMath::Max(0.0f, HitFeedbackCooldown);

	if (bCooldownReady)
	{
		LastHitFeedbackTime = Now;
		TriggerLocalHitFlash(bShieldAbsorbedOnly);

		if (HitSpineFlinchMultiplier > 0.0f)
		{
			AddSpineRecoilKick(HitSpineFlinchMultiplier * ClampedIntensity);
		}

		if (IsLocallyControlled())
		{
			if (CameraComponent && HitCameraFovPunchDeg > 0.0f)
			{
				CameraComponent->TriggerHitFovPunch(-HitCameraFovPunchDeg * ClampedIntensity);
			}

			if (HitCameraShakeClass)
			{
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					PC->ClientStartCameraShake(HitCameraShakeClass, ClampedIntensity);
				}
			}
		}
	}

	if (IsLocallyControlled())
	{
		if (HitSound && (Now - LastHitSoundTime) >= FMath::Max(0.0f, HitSoundCooldown))
		{
			LastHitSoundTime = Now;
			UGameplayStatics::PlaySound2D(this, HitSound, 0.85f);
		}

		OnCharacterHitFeedback.Broadcast(DamageOrigin, bHasDamageOrigin, bShieldAbsorbedOnly, ClampedIntensity);
	}
}

void ALSCharacterBase::TriggerLocalHitFlash(bool bShieldAbsorbedOnly)
{
	if (!bEnableHitFlash || IsDead() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = GetMesh();
	UWorld* World = GetWorld();
	if (!MeshComp || !World)
	{
		return;
	}

	EnsureFlashMaterialsCached();
	ActiveHitFlashColor = bShieldAbsorbedOnly ? ShieldHitFlashColor : HitFlashColor;

	if (HitFlashOverlayMaterial)
	{
		if (!OverlayHitFlashMID)
		{
			OverlayHitFlashMID = UMaterialInstanceDynamic::Create(HitFlashOverlayMaterial, this);
		}
		if (OverlayHitFlashMID)
		{
			if (HitFlashOverlayAlphaParamName != NAME_None)
			{
				OverlayHitFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, 1.0f);
			}
			MeshComp->SetOverlayMaterial(OverlayHitFlashMID);
		}
		else
		{
			MeshComp->SetOverlayMaterial(HitFlashOverlayMaterial);
		}
		bIsHitFlashing = true;
	}
	else if (!CachedFlashSlotParams.IsEmpty())
	{
		for (const FLSCharacterFlashSlotParam& Entry : CachedFlashSlotParams)
		{
			if (Entry.MID)
			{
				Entry.MID->SetVectorParameterValue(Entry.ParamName, ActiveHitFlashColor);
			}
		}
		bIsHitFlashing = true;
	}

	if (bIsHitFlashing)
	{
		HitFlashStartTime = World->GetTimeSeconds();
		if (!World->GetTimerManager().IsTimerActive(HitFlashTimerHandle))
		{
			World->GetTimerManager().SetTimer(HitFlashTimerHandle, this, &ALSCharacterBase::UpdateHitFlash, 0.015f, true);
		}
	}
}

void ALSCharacterBase::EnsureFlashMaterialsCached()
{
	if (bHasCachedFlashMaterials || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp)
	{
		return;
	}

	bHasCachedFlashMaterials = true;

	if (HitFlashOverlayMaterial)
	{
		OverlayHitFlashMID = UMaterialInstanceDynamic::Create(HitFlashOverlayMaterial, this);
		return;
	}

	// 同时兼容 M_AnimMan_Default (BaseColor) 与 M_Mannequin_Body (BaseColor/SecondaryColor/JointsColor) 及常见自发光/着色参数
	TArray<FName, TInlineAllocator<6>> CandidateParams;
	auto AddCandidate = [&CandidateParams](FName ParamName)
	{
		if (ParamName != NAME_None && !CandidateParams.Contains(ParamName))
		{
			CandidateParams.Add(ParamName);
		}
	};
	AddCandidate(HitFlashColorParamName);
	AddCandidate(FName(TEXT("BaseColor")));
	AddCandidate(FName(TEXT("SecondaryColor")));
	AddCandidate(FName(TEXT("JointsColor")));
	AddCandidate(FName(TEXT("Tint")));
	AddCandidate(FName(TEXT("EmissiveColor")));

	const int32 NumMaterials = MeshComp->GetNumMaterials();
	for (int32 SlotIdx = 0; SlotIdx < NumMaterials; ++SlotIdx)
	{
		UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamic(SlotIdx);
		if (!MID)
		{
			continue;
		}

		for (const FName ParamName : CandidateParams)
		{
			FLinearColor OrigColor = FLinearColor::White;
			if (MID->GetVectorParameterValue(FHashedMaterialParameterInfo(ParamName), OrigColor))
			{
				FLSCharacterFlashSlotParam Entry;
				Entry.MID = MID;
				Entry.ParamName = ParamName;
				Entry.OriginalColor = OrigColor;
				CachedFlashSlotParams.Add(MoveTemp(Entry));
			}
		}
	}
}

void ALSCharacterBase::UpdateHitFlash()
{
	UWorld* World = GetWorld();
	if (!World || IsDead() || !bIsHitFlashing)
	{
		StopHitFlash();
		return;
	}

	const float Elapsed = static_cast<float>(World->GetTimeSeconds() - HitFlashStartTime);
	if (Elapsed >= HitFlashDuration || HitFlashDuration <= KINDA_SMALL_NUMBER)
	{
		StopHitFlash();
		return;
	}

	const float Alpha = 1.0f - FMath::Clamp(Elapsed / HitFlashDuration, 0.0f, 1.0f);
	if (HitFlashOverlayMaterial)
	{
		if (OverlayHitFlashMID && HitFlashOverlayAlphaParamName != NAME_None)
		{
			OverlayHitFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, Alpha);
		}
	}
	else
	{
		for (const FLSCharacterFlashSlotParam& Entry : CachedFlashSlotParams)
		{
			if (Entry.MID)
			{
				Entry.MID->SetVectorParameterValue(Entry.ParamName, FMath::Lerp(Entry.OriginalColor, ActiveHitFlashColor, Alpha));
			}
		}
	}
}

void ALSCharacterBase::StopHitFlash()
{
	bIsHitFlashing = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitFlashTimerHandle);
	}

	if (HitFlashOverlayMaterial)
	{
		if (OverlayHitFlashMID && HitFlashOverlayAlphaParamName != NAME_None)
		{
			OverlayHitFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, 0.0f);
		}
		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			MeshComp->SetOverlayMaterial(nullptr);
		}
		return;
	}

	for (const FLSCharacterFlashSlotParam& Entry : CachedFlashSlotParams)
	{
		if (Entry.MID)
		{
			Entry.MID->SetVectorParameterValue(Entry.ParamName, Entry.OriginalColor);
		}
	}
}