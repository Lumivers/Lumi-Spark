#include "LSEnemyBase.h"
#include "Core/LSDebugHelpers.h"
#include "LSAIController.h"
#include "LSEnemyDataAsset.h"
#include "Character/LSHealthComponent.h"
#include "Element/LSElementComponent.h"
#include "Combat/LSShieldComponent.h"
#include "Combat/LSThreatComponent.h"
#include "Character/LSEnergyComponent.h"
#include "Character/LSCharacterBase.h"
#include "Core/LSEventBus.h"
#include "Core/LSGameState.h"
#include "Core/LSPlayerController.h"
#include "Extraction/ULSCorrosionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/WidgetComponent.h"
#include "PhysicsEngine/PhysicalAnimationComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UI/LSFloatingHealthBarWidget.h"
#include "Engine/DamageEvents.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Weapon/LSWeaponBase.h"
#include "Weapon/Weapons/LSLauncherProjectile.h"
#include "Weapon/LSElementalField.h"
#include "Sound/SoundAttenuation.h"

ALSEnemyBase::ALSEnemyBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	// 装配专职战斗组件
	HealthComponent = CreateDefaultSubobject<ULSHealthComponent>(TEXT("HealthComp"));
	ElementComponent = CreateDefaultSubobject<ULSElementComponent>(TEXT("ElementComp"));
	ShieldComponent = CreateDefaultSubobject<ULSShieldComponent>(TEXT("ShieldComp"));
	ThreatComponent = CreateDefaultSubobject<ULSThreatComponent>(TEXT("ThreatComp"));
	PhysicalAnimationComponent = CreateDefaultSubobject<UPhysicalAnimationComponent>(TEXT("PhysicalAnimationComp"));
	if (PhysicalAnimationComponent)
	{
		// 保持引擎标准的 TG_PrePhysics：必须在骨骼动画求值之后、Chaos 物理步进与 EndPhysics 混合之前更新 TargetActor
		PhysicalAnimationComponent->PrimaryComponentTick.TickGroup = TG_PrePhysics;
	}

	// 头顶血条组件装配（挂载至胶囊体正上方 + 屏幕空间底部居中对齐，确保上方弹出元素角标时不向下压扁血条）
	HealthBarComponent = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBarComp"));
	HealthBarComponent->SetupAttachment(RootComponent);
	HealthBarComponent->SetRelativeLocation(FVector(0.0f, 0.0f, 116.0f));
	HealthBarComponent->SetWidgetClass(ULSFloatingHealthBarWidget::StaticClass());
	HealthBarComponent->SetWidgetSpace(EWidgetSpace::Screen);
	HealthBarComponent->SetDrawAtDesiredSize(bHealthBarUseDesiredSize);
	HealthBarComponent->SetDrawSize(HealthBarDrawSize);
	HealthBarComponent->SetPivot(FVector2D(0.5f, 1.0f));
	HealthBarComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 敌人碰撞通道配置：胶囊体与骨骼网格体确保阻挡武器射线 Visibility
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	if (GetMesh())
	{
		GetMesh()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		GetMesh()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		GetMesh()->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		GetMesh()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
	}

	// 绑定战术 AI 控制器与生成/放置即附身
	AIControllerClass = ALSAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// ─── 运动与转向平滑配置 ───
	// 禁用控制器强制硬同步 Yaw，交由 CharacterMovementComponent 物理平滑旋转
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true; // 随寻路移动速度方向自动转向
		MoveComp->bUseControllerDesiredRotation = false;
		MoveComp->RotationRate = FRotator(0.0f, 600.0f, 0.0f); // 敏捷转向角速度（度/秒）
		MoveComp->MaxStepHeight = 45.0f;
		MoveComp->SetWalkableFloorAngle(50.0f);
	}
}

void ALSEnemyBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALSEnemyBase, bIsInCombat);
	DOREPLIFETIME(ALSEnemyBase, ExternalSpeedMultiplier);
	DOREPLIFETIME(ALSEnemyBase, ActiveHitSlowMultiplier);
	DOREPLIFETIME(ALSEnemyBase, ActiveFieldSlowMultiplier);
}

// ILSInteractableInterface 交互接口实现
bool ALSEnemyBase::CanInteract(AActor* Interactor) const
{
	if (!bAllowBackstabExecution || bIsDead || !Interactor)
	{
		return false;
	}
	
	// 目标已死亡判定
	if (HealthComponent && HealthComponent->IsDead())
	{
		return false;
	}
	
	const FVector EnemyLoc = GetActorLocation();
	const FVector InteractorLoc = Interactor->GetActorLocation();
	
	// 1. 高度差校验（防止跳在头顶或上下楼梯误触）
	if (FMath::Abs(EnemyLoc.Z - InteractorLoc.Z) > 100.0f)
	{
		return false;
	}
	
	// 2. 水平距离校验（默认 2.3 米内）
	const float DistSq2D = FVector::DistSquared2D(EnemyLoc, InteractorLoc);
	if (DistSq2D > FMath::Square(BackstabMaxDistance))
	{
		return false;
	}
	
	// 3. 背后空间点积校验（核心几何计算）
	const FVector EnemyForward = GetActorForwardVector().GetSafeNormal2D();
	const FVector ToInteractor = (InteractorLoc - EnemyLoc).GetSafeNormal2D();
	
	// 当玩家处于怪的正背后时，ToInteractor 与 EnemyForward 反向，点积趋近于 -1.0
	// 这里取 Dot < -0.4f，相当于怪物背后约 132° 的后向扇形夹角
	const float BehindDot = FVector::DotProduct(EnemyForward, ToInteractor);
	if (BehindDot > -0.4f)
	{
		return false; // 未在背后扇形区域
	}
	
	// 4. 玩家朝向校验（玩家必须面朝怪物背部）
	const FVector InteractorForward = Interactor->GetActorForwardVector().GetSafeNormal2D();
	const float FacingDot = FVector::DotProduct(InteractorForward, EnemyForward);
	if (FacingDot < 0.2f)
	{
		return false; // 玩家未朝向怪物背部（如背对背）
	}
	
	return true;
}

FText ALSEnemyBase::GetInteractPrompt(AActor* Interactor) const
{
	return NSLOCTEXT("LumiSpark", "XenoBladePrompt", "按 [F] 异体刃背后处决 (-75% HP / 破盾)");
}

void ALSEnemyBase::OnInteractComplete(AActor* Interactor)
{
	// 按 F 瞬发处决
	ExecuteXenoBlade(Interactor);
}

bool ALSEnemyBase::ExecuteXenoBlade(AActor* Interactor)
{
	if (!HasAuthority()) return false;
	if (bIsDead || !HealthComponent || HealthComponent->IsDead()) return false;

	// 1. 瞬碎所有元素护盾
	if (ShieldComponent)
	{
		ShieldComponent->ShatterAllShields();
	}

	// 2. 根据怪物品级确定处决伤害（普通小怪 100% / 精英怪 50% / Boss 25%）
	float DamageRatio = 1.0f; // 默认普通小怪 100% 斩杀
	if (EnemyDataAsset)
	{
		if (EnemyDataAsset->EnemyIDTag == LSTags::TAG_Enemy_Type_Boss || ActiveGameplayTags.HasTag(LSTags::TAG_Enemy_Type_Boss))
		{
			DamageRatio = 0.25f; // 首领 Boss 25%
		}
		else if (EnemyDataAsset->EnemyIDTag == LSTags::TAG_Enemy_Type_Elite || ActiveGameplayTags.HasTag(LSTags::TAG_Enemy_Type_Elite))
		{
			DamageRatio = 0.50f; // 精英怪 50%
		}
	}

	const float MaxHP = HealthComponent->GetMaxHealth();
	const float ExecutionDamage = MaxHP * DamageRatio;

	// 3. 造成技能穿透伤害
	HealthComponent->TakeDamage(ExecutionDamage, LSTags::TAG_Damage_Type_Skill, Interactor, Interactor ? Interactor->GetInstigatorController() : nullptr);

	// 非致死处决（精英怪/Boss）触发受击音效与局部受击反馈
	if (!bIsDead && !HealthComponent->IsDead())
	{
		TryPlayHitSound();
		const FVector ExecutionDir = Interactor ? (GetActorLocation() - Interactor->GetActorLocation()).GetSafeNormal() : GetActorForwardVector();
		TriggerNonLethalHitFeedback(GetActorLocation(), ExecutionDir, HitReactFallbackBoneName);
	}

	OnXenoBladeExecuted.Broadcast(this, Interactor, ExecutionDamage);

	FString RankName = DamageRatio >= 1.0f ? TEXT("普通小怪") : (DamageRatio >= 0.5f ? TEXT("精英怪") : TEXT("首领Boss"));
	LS_SCREEN_DEBUG(-1, 3.5f, FColor::Red, FString::Printf(TEXT("【战术处决】对【%s】造成 %.0f 真实伤害（%.0f%% 生命），护盾已破除！"), *RankName, ExecutionDamage, DamageRatio * 100.0f));

	return true;
}

void ALSEnemyBase::BeginPlay()
{
	Super::BeginPlay();

	// 运行时强制生效平滑转向与移动朝向（防御既有蓝图资产已序列化旧 CDO 默认值的问题）
	bUseControllerRotationYaw = false;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->bOrientRotationToMovement = true;
		MoveComp->RotationRate = FRotator(0.0f, 600.0f, 0.0f);
	}

	// 初始化骨骼网格体物理受击碰撞及受击闪白材质缓存（存活期间忽略 Pawn/PhysicsBody/WorldStatic，避免受击晃动的手臂挂蹭墙体或尸体）
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		MeshComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		MeshComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
		if (bEnablePhysicalHitReact)
		{
			MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
	}

	if (PhysicalAnimationComponent)
	{
		PhysicalAnimationComponent->PrimaryComponentTick.TickGroup = TG_PrePhysics;
		PhysicalAnimationComponent->SetComponentTickEnabled(false);
	}

	if (bEnableHitFlash && GetNetMode() != NM_DedicatedServer)
	{
		EnsureFlashMaterialsCached();
	}

	// 1. 确保在单机或服务端必定拥有 AI 控制器附身（防御蓝图拖放放置时丢失 AutoPossessAI）
	if (!GetController() && HasAuthority())
	{
		if (AIControllerClass)
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AController* NewAIC = GetWorld()->SpawnActor<AController>(AIControllerClass, GetActorTransform(), SpawnParams);
			if (NewAIC)
			{
				NewAIC->Possess(this);
				UE_LOG(LogTemp, Warning, TEXT("🤖 [ALSEnemyBase] BeginPlay 成功兜底生成并附身 AIController: %s"), *NewAIC->GetName());
			}
		}
	}

	// 2. 绑定生命组件的死亡/血量变动广播与元素附着变更广播
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddDynamic(this, &ALSEnemyBase::HandleHealthComponentDeath);
		HealthComponent->OnHealthChanged.AddDynamic(this, &ALSEnemyBase::HandleHealthChanged);
	}
	if (ElementComponent && GetNetMode() != NM_DedicatedServer)
	{
		ElementComponent->OnAuraChanged.AddDynamic(this, &ALSEnemyBase::HandleAuraChanged);
	}

	// 3. 从 EnemyDataAsset 资产初始化属性与抗性，并接入多人联机动态血量缩放
	const float DynamicHealthMult = HasAuthority() ? ALSGameState::GetCurrentHealthMultiplier(this) : 1.0f;
	if (EnemyDataAsset)
	{
		CachedResistances = EnemyDataAsset->Resistances;

		if (HealthComponent && HasAuthority())
		{
			HealthComponent->InitializeHealth(EnemyDataAsset->MaxHealth * DynamicHealthMult);
		}

		if (EnemyDataAsset->bDefaultSuperArmor)
		{
			ActiveGameplayTags.AddTag(LSTags::TAG_State_SuperArmor);
		}
	}
	else if (HealthComponent && HasAuthority() && !FMath::IsNearlyEqual(DynamicHealthMult, 1.0f))
	{
		HealthComponent->InitializeHealth(HealthComponent->GetMaxHealth() * DynamicHealthMult);
	}

	// 无论是否配置了 DataAsset，均统一初始化基础巡逻移速
	SetCombatMovementSpeed(false);

	// 4. 装配并初始化头顶常驻绿血条（Dedicated Server 无需构建 UI 控件）
	if (HealthBarComponent && GetNetMode() != NM_DedicatedServer)
	{
		// 统一挂回胶囊体并依据缩放后半高自动落在头顶上方，避免旧蓝图残留 head 骨骼附着导致的轴向偏移
		if (GetCapsuleComponent())
		{
			HealthBarComponent->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
			HealthBarComponent->SetRelativeLocation(FVector(0.0f, 0.0f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + HealthBarHeadClearance));
		}

		HealthBarComponent->SetWidgetSpace(EWidgetSpace::Screen);
		HealthBarComponent->SetDrawAtDesiredSize(bHealthBarUseDesiredSize);
		HealthBarComponent->SetDrawSize(HealthBarDrawSize);
		HealthBarComponent->SetPivot(FVector2D(0.5f, 1.0f));

		if (!HealthBarComponent->GetWidgetClass())
		{
			HealthBarComponent->SetWidgetClass(ULSFloatingHealthBarWidget::StaticClass());
		}
		if (!HealthBarComponent->GetUserWidgetObject())
		{
			HealthBarComponent->InitWidget();
		}

		if (ULSFloatingHealthBarWidget* BarWidget = Cast<ULSFloatingHealthBarWidget>(HealthBarComponent->GetUserWidgetObject()))
		{
			if (HealthComponent)
			{
				BarWidget->UpdateHealth(HealthComponent->GetCurrentHealth(), HealthComponent->GetMaxHealth());
			}
			if (ElementComponent)
			{
				BarWidget->UpdateElementAuras(ElementComponent->GetActiveElementTags());
			}
		}

		HealthBarComponent->SetVisibility(true);
		HealthBarComponent->UpdateWidget();
	}
}

AActor* ALSEnemyBase::ResolveCombatInstigatorActor(AActor* DamageCauser, AController* EventInstigator) const
{
	if (EventInstigator)
	{
		if (APawn* InstigatorPawn = EventInstigator->GetPawn())
		{
			return InstigatorPawn;
		}
	}

	AActor* Current = DamageCauser;
	for (int32 Depth = 0; Depth < 4 && Current; ++Depth)
	{
		if (APawn* Pawn = Cast<APawn>(Current))
		{
			return Pawn;
		}
		if (APawn* InstigatorPawn = Current->GetInstigator())
		{
			return InstigatorPawn;
		}
		Current = Current->GetOwner();
	}

	return nullptr;
}

FGameplayTag ALSEnemyBase::ResolveDamageElementTag(AActor* DamageCauser) const
{
	if (!DamageCauser)
	{
		return FGameplayTag();
	}
	if (const ALSWeaponBase* Weapon = Cast<ALSWeaponBase>(DamageCauser))
	{
		return Weapon->GetElementTag();
	}
	if (const ALSLauncherProjectile* Projectile = Cast<ALSLauncherProjectile>(DamageCauser))
	{
		return Projectile->GetElementTag();
	}
	if (const ALSElementalField* Field = Cast<ALSElementalField>(DamageCauser))
	{
		return Field->GetElementTag();
	}
	return FGameplayTag();
}

float ALSEnemyBase::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (bIsDead || DamageAmount <= 0.0f) return 0.0f;

	// 解包出真正的攻击者 Pawn（避免将 BP_Rifle 等武器或领域 Actor 误记为仇恨与击杀者）
	AActor* InstigatorPawn = ResolveCombatInstigatorActor(DamageCauser, EventInstigator);
	LastDamageCauser = InstigatorPawn ? InstigatorPawn : DamageCauser;
	LastDamageInstigator = EventInstigator;

	// 记录受击物理信息（若为点伤害提取精确打击点、骨骼和射击方向，供死亡布娃娃继承动量）
	if (DamageEvent.IsOfType(FPointDamageEvent::ClassID))
	{
		const FPointDamageEvent* PointDmg = static_cast<const FPointDamageEvent*>(&DamageEvent);
		LastHitLocation = PointDmg->HitInfo.ImpactPoint;
		LastHitBoneName = PointDmg->HitInfo.BoneName;
		LastHitDirection = PointDmg->ShotDirection;
	}
	else
	{
		LastHitLocation = GetActorLocation();
		LastHitBoneName = NAME_None;
		LastHitDirection = DamageCauser ? (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal() : -GetActorForwardVector();
	}

	// 1. 解析伤害中的元素属性并应用元素抗性减免
	float AdjustedDamage = DamageAmount;
	const FGameplayTag DmgElement = ResolveDamageElementTag(DamageCauser);

	if (DmgElement.IsValid() && CachedResistances.Contains(DmgElement))
	{
		const float ResFactor = FMath::Clamp(CachedResistances[DmgElement], -1.0f, 1.0f);
		AdjustedDamage *= (1.0f - ResFactor);
	}

	const float PostResistanceDamage = AdjustedDamage;

	// 2. 先走多层元素破盾判定 (ShieldComponent)
	if (ShieldComponent && ShieldComponent->HasActiveShield())
	{
		AdjustedDamage = ShieldComponent->AbsorbDamage(AdjustedDamage, DmgElement, InstigatorPawn ? InstigatorPawn : DamageCauser);
	}

	// 3. 记录仇恨值 (ThreatComponent)：严格记入解析出的攻击者 Pawn，并通知 AI 控制器用于塔防仇恨阈值判定
	if (ThreatComponent && InstigatorPawn)
	{
		ThreatComponent->AddThreatFromDamage(InstigatorPawn, AdjustedDamage, false);
		if (ALSAIController* AIC = Cast<ALSAIController>(GetController()))
		{
			AIC->NotifyDamagedByAttacker(InstigatorPawn, PostResistanceDamage);
		}
	}

	// 4. 剩余伤害移交生命组件
	if (HealthComponent && AdjustedDamage > 0.0f)
	{
		HealthComponent->TakeDamage(AdjustedDamage, DmgElement, InstigatorPawn ? InstigatorPawn : DamageCauser, EventInstigator);

		if (GEngine && LSDebug::IsScreenDebugEnabled())
		{
			const float CurHP = HealthComponent->GetCurrentHealth();
			const float MaxHP = HealthComponent->GetMaxHealth();
#if WITH_EDITOR
			const FString DisplayName = GetActorLabel();
#else
			const FString DisplayName = GetName();
#endif
			// 使用固定 Key 2002 原地单行刷新，连射受击时动态更新生命值数字
			GEngine->AddOnScreenDebugMessage(2002, 1.5f, FColor::Orange,
				FString::Printf(TEXT("💥 [受击] %s 承受: %.1f | 剩余生命: %.1f / %.1f"),
					*DisplayName, AdjustedDamage, CurHP, MaxHP));
		}
	}

	// 5. 播放受击音效、受击减速与非致死受击视听/物理反馈（致死一击交由 OnDeath 播放死亡音效与全身布娃娃）
	if (PostResistanceDamage > 0.0f && !bIsDead && (!HealthComponent || !HealthComponent->IsDead()))
	{
		TryPlayHitSound();
		TriggerNonLethalHitFeedback(LastHitLocation, LastHitDirection, LastHitBoneName);

		// 地面领域持续灼烧等 DoT 不触发子弹级受击减速，其余直接命中均触发受击减速
		const bool bIsFieldDoT = DamageCauser && DamageCauser->IsA<ALSElementalField>();
		if (!bIsFieldDoT)
		{
			ApplyHitSlow();
		}
	}

	// 6. 受击即刻唤醒 AI 索敌与警戒对准（防止被从背后偷袭时发呆）
	if (ALSAIController* AIC = Cast<ALSAIController>(GetController()))
	{
		if (InstigatorPawn)
		{
			AIC->ForceAggroTarget(InstigatorPawn);
		}
	}

	return AdjustedDamage;
}

void ALSEnemyBase::SetCombatMovementSpeed(bool bInCombat)
{
	if (bIsInCombat != bInCombat)
	{
		bIsInCombat = bInCombat;
	}
	UpdateMovementSpeed();
}

void ALSEnemyBase::SetExternalSpeedMultiplier(float NewMultiplier)
{
	ExternalSpeedMultiplier = FMath::Max(0.1f, NewMultiplier);
	UpdateMovementSpeed();
}

float ALSEnemyBase::ComputeEffectiveSlowMultiplier(float RawSlowMultiplier) const
{
	const float ClampedRaw = FMath::Clamp(RawSlowMultiplier, 0.1f, 1.0f);
	if (!HasSuperArmor())
	{
		return ClampedRaw;
	}

	const float Resistance = EnemyDataAsset
		? FMath::Clamp(EnemyDataAsset->SuperArmorSlowResistance, 0.0f, 1.0f)
		: FMath::Clamp(DefaultSuperArmorSlowResistance, 0.0f, 1.0f);

	// 霸体按抗性比例削减减速幅度（如 35% 减速配 0.5 抗性 -> 实际减速 17.5%）
	const float EffectiveSlowRatio = (1.0f - ClampedRaw) * (1.0f - Resistance);
	return FMath::Clamp(1.0f - EffectiveSlowRatio, 0.1f, 1.0f);
}

void ALSEnemyBase::ApplySlowChannel(float& ChannelMultiplier, FTimerHandle& TimerHandle, FTimerDelegate ClearCallback, float RawMultiplier, float Duration)
{
	if (!HasAuthority() || bIsDead || Duration <= 0.0f)
	{
		return;
	}

	const float EffectiveMultiplier = ComputeEffectiveSlowMultiplier(RawMultiplier);
	if (EffectiveMultiplier >= 1.0f - KINDA_SMALL_NUMBER)
	{
		return;
	}

	// 取更强减速倍率并刷新计时，避免弱减速冲掉强减速
	ChannelMultiplier = FMath::Min(ChannelMultiplier, EffectiveMultiplier);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(TimerHandle, MoveTemp(ClearCallback), Duration, false);
	}
	UpdateMovementSpeed();
}

void ALSEnemyBase::ClearSlowChannel(float& ChannelMultiplier, FTimerHandle& TimerHandle)
{
	ChannelMultiplier = 1.0f;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TimerHandle);
	}
	UpdateMovementSpeed();
}

void ALSEnemyBase::ApplyHitSlow(float OverrideMultiplier, float OverrideDuration)
{
	const bool bSlowEnabled = EnemyDataAsset ? EnemyDataAsset->bEnableHitSlow : bEnableHitSlowFallback;
	if (!bSlowEnabled)
	{
		return;
	}

	const float RawMultiplier = (OverrideMultiplier > 0.0f)
		? OverrideMultiplier
		: (EnemyDataAsset ? EnemyDataAsset->HitSlowMultiplier : DefaultHitSlowMultiplier);

	const float Duration = (OverrideDuration > 0.0f)
		? OverrideDuration
		: (EnemyDataAsset ? EnemyDataAsset->HitSlowDuration : DefaultHitSlowDuration);

	ApplySlowChannel(
		ActiveHitSlowMultiplier,
		HitSlowTimerHandle,
		FTimerDelegate::CreateUObject(this, &ALSEnemyBase::ClearHitSlow),
		RawMultiplier,
		Duration);

	if (IsSlowed())
	{
		UE_LOG(LogTemp, Log, TEXT("[受击减速] %s 移速降至 %.0f cm/s (倍率 %.2f, 持续 %.2fs)"),
			*GetName(), GetEffectiveMoveSpeed(), ActiveHitSlowMultiplier, Duration);
		LS_SCREEN_DEBUG(2010, 1.5f, FColor::Cyan,
			FString::Printf(TEXT("❄️ [受击减速] %s 移速: %.0f cm/s (%.0f%%)"),
				*GetName(), GetEffectiveMoveSpeed(), ActiveHitSlowMultiplier * 100.0f));
	}
}

void ALSEnemyBase::ApplyFieldSlow(float SlowMultiplier, float Duration)
{
	ApplySlowChannel(
		ActiveFieldSlowMultiplier,
		FieldSlowTimerHandle,
		FTimerDelegate::CreateUObject(this, &ALSEnemyBase::ClearFieldSlow),
		SlowMultiplier,
		Duration);
}

void ALSEnemyBase::ClearHitSlow()
{
	ClearSlowChannel(ActiveHitSlowMultiplier, HitSlowTimerHandle);
	if (!bIsDead)
	{
		UE_LOG(LogTemp, Log, TEXT("[受击减速] %s 受击减速结束，恢复移速 %.0f cm/s"), *GetName(), GetEffectiveMoveSpeed());
		LS_SCREEN_DEBUG(2010, 1.2f, FColor::Green,
			FString::Printf(TEXT("✅ [受击减速结束] %s 恢复移速: %.0f cm/s"), *GetName(), GetEffectiveMoveSpeed()));
	}
}

void ALSEnemyBase::ClearFieldSlow()
{
	ClearSlowChannel(ActiveFieldSlowMultiplier, FieldSlowTimerHandle);
}

float ALSEnemyBase::GetEffectiveMoveSpeed() const
{
	if (const UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		return MoveComp->MaxWalkSpeed;
	}
	return 0.0f;
}

void ALSEnemyBase::UpdateMovementSpeed()
{
	if (bIsDead)
	{
		return;
	}

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp)
	{
		return;
	}

	// 1. 计算基础目标移速（优先读取 EnemyDataAsset，未配置时回退至可在蓝图面板直接调整的默认值）
	const float RawBaseSpeed = EnemyDataAsset
		? (bIsInCombat ? EnemyDataAsset->CombatRunSpeed : EnemyDataAsset->PatrolWalkSpeed)
		: (bIsInCombat ? DefaultCombatRunSpeed : DefaultPatrolWalkSpeed);
	const float ScaledBaseSpeed = FMath::Max(0.0f, RawBaseSpeed * ExternalSpeedMultiplier);

	// 2. 汇算受击减速与元素领域减速（取最强的减速通道，防止叠乘导致彻底定死）
	const float CombinedSlow = FMath::Clamp(FMath::Min(ActiveHitSlowMultiplier, ActiveFieldSlowMultiplier), 0.1f, 1.0f);
	const bool bCurrentlySlowed = CombinedSlow < (1.0f - KINDA_SMALL_NUMBER);

	if (bCurrentlySlowed)
	{
		ActiveGameplayTags.AddTag(LSTags::TAG_State_Slowed);
		const float FloorSpeed = FMath::Min(ScaledBaseSpeed, MinSlowedMoveSpeed);
		MoveComp->MaxWalkSpeed = FMath::Max(FloorSpeed, ScaledBaseSpeed * CombinedSlow);
	}
	else
	{
		ActiveGameplayTags.RemoveTag(LSTags::TAG_State_Slowed);
		MoveComp->MaxWalkSpeed = ScaledBaseSpeed;
	}
}

void ALSEnemyBase::OnRep_MovementSpeedState()
{
	UpdateMovementSpeed();
}

void ALSEnemyBase::HandleHealthComponentDeath()
{
	AActor* Killer = ResolveCombatInstigatorActor(LastDamageCauser.Get(), LastDamageInstigator.Get());
	if (!Killer)
	{
		Killer = LastDamageCauser.Get();
	}
	OnDeath(Killer);
}

void ALSEnemyBase::HandleHealthChanged(float CurrentHealth, float MaxHealth, bool bIsDamage)
{
	if (bIsDead) return;

	// 1. 同步刷新 UWidgetComponent 挂载的头顶血条控件
	if (HealthBarComponent)
	{
		if (!HealthBarComponent->GetUserWidgetObject())
		{
			HealthBarComponent->InitWidget();
		}
		if (ULSFloatingHealthBarWidget* BarWidget = Cast<ULSFloatingHealthBarWidget>(HealthBarComponent->GetUserWidgetObject()))
		{
			BarWidget->UpdateHealth(CurrentHealth, MaxHealth);
		}
	}

	// 2. 3D 即时头顶紧凑血条显示（受击瞬间在头顶清晰显现，免去任何手动蓝图配置）
	if (bIsDamage && CurrentHealth > 0.0f && LSDebug::IsWorldHealthTextEnabled())
	{
		FVector HeadPos = GetActorLocation() + FVector(0.0f, 0.0f, 95.0f);
		if (GetMesh() && GetMesh()->DoesSocketExist(FName("head")))
		{
			HeadPos = GetMesh()->GetSocketLocation(FName("head")) + FVector(0.0f, 0.0f, 25.0f);
		}

		const float Pct = MaxHealth > 0.0f ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
		const FColor HealthColor = FColor::MakeRedToGreenColorFromScalar(Pct);
		const FString HealthStr = FString::Printf(TEXT("[%.0f / %.0f]"), CurrentHealth, MaxHealth);

		// 在头顶显示清晰小巧的血量数值，存活 1.2 秒（受击刷新）
		DrawDebugString(GetWorld(), HeadPos, HealthStr, nullptr, HealthColor, 1.2f, true, 1.0f);
	}
}

void ALSEnemyBase::HandleAuraChanged(const TArray<FGameplayTag>& ActiveElements)
{
	if (bIsDead || !HealthBarComponent || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (!HealthBarComponent->GetUserWidgetObject())
	{
		HealthBarComponent->InitWidget();
	}

	if (ULSFloatingHealthBarWidget* BarWidget = Cast<ULSFloatingHealthBarWidget>(HealthBarComponent->GetUserWidgetObject()))
	{
		BarWidget->UpdateElementAuras(ActiveElements);
	}
}

void ALSEnemyBase::OnDeath(AActor* Killer)
{
	if (bIsDead) return;
	bIsDead = true;

	ActiveGameplayTags.AddTag(LSTags::TAG_State_Dead);

	// 1. 战术正向解压：击杀变异体回退玩家地脉侵蚀度
	ApplyCorrosionReductionToKiller(Killer);

	// 2. 掉落元素能量微粒与视听反馈
	SpawnEnergyParticles(Killer);

	// 3. 隐藏头顶血条与元素附着标（同步刷新屏幕组件避免死亡当帧残留一帧）
	if (HealthBarComponent)
	{
		if (ULSFloatingHealthBarWidget* BarWidget = Cast<ULSFloatingHealthBarWidget>(HealthBarComponent->GetUserWidgetObject()))
		{
			BarWidget->UpdateElementAuras(TArray<FGameplayTag>());
		}
		HealthBarComponent->SetVisibility(false);
		HealthBarComponent->UpdateWidget();
	}

	// 4. 播放死亡音效（Dedicated Server 跳过本地音频）
	if (DeathSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DeathSound, GetActorLocation(), 1.0f, 1.0f, 0.0f, EnemySoundAttenuation);
	}

	// 5. 全局事件总线广播击杀事件（供 HUD、任务与搜打撤战后结算系统订阅）
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnEnemyKilled.Broadcast(this, Killer);
	}

	// 6. 停止移动组件并禁用 Tick，防止死后继续消耗物理寻路开销
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
		MoveComp->DisableMovement();
		MoveComp->SetComponentTickEnabled(false);
	}

	// 7. 关闭胶囊体碰撞（防止死尸阻挡玩家射击射线或移动走位）
	if (UCapsuleComponent* Capsule = GetCapsuleComponent())
	{
		Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	}

	// 8. 解除 AI 控制器附身并停止寻路与感知聚焦
	if (AController* C = GetController())
	{
		C->StopMovement();
		if (AAIController* AIC = Cast<AAIController>(C))
		{
			AIC->ClearFocus(EAIFocusPriority::Gameplay);
		}
		DetachFromControllerPendingDestroy();
	}

	// 9. 清理非致死受击反馈与减速状态（清除残余闪白、减速定时器并解绑物理动画约束）
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HitFeedbackTimerHandle);
		World->GetTimerManager().ClearTimer(HitSlowTimerHandle);
		World->GetTimerManager().ClearTimer(FieldSlowTimerHandle);
	}
	ActiveHitSlowMultiplier = 1.0f;
	ActiveFieldSlowMultiplier = 1.0f;
	ActiveGameplayTags.RemoveTag(LSTags::TAG_State_Slowed);
	StopHitFlash();
	StopPhysicalHitReact();
	if (PhysicalAnimationComponent)
	{
		PhysicalAnimationComponent->SetSkeletalMeshComponent(nullptr);
	}
	bPhysicalAnimConfigured = false;

	// 10. 物理布娃娃系统（Ragdoll）倒地或播放死亡动画蒙太奇
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (bUseRagdollDeath || !DeathMontage)
		{
			// 设置布娃娃碰撞 Profile（对场景静态/物理体 Block，对 Pawn/Camera 忽略）
			MeshComp->SetCollisionProfileName(TEXT("Ragdoll"));
			MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);

			// 开启骨骼网格体全物理模拟
			MeshComp->SetAllBodiesPhysicsBlendWeight(1.0f);
			MeshComp->SetAllBodiesSimulatePhysics(true);
			MeshComp->SetSimulatePhysics(true);
			// 清除死亡瞬间遗留的高速角速度，防止生前受击回弹余波导致布娃娃倒地四肢扭曲
			MeshComp->SetAllPhysicsAngularVelocityInRadians(FVector::ZeroVector);
			MeshComp->WakeAllRigidBodies();
			MeshComp->bBlendPhysics = true;

			// 仅当物理模拟已激活时施加冲量，彻底消除底层未激活时的黄色警告！
			if (MeshComp->IsSimulatingPhysics())
			{
				FVector Impulse = LastHitDirection.GetSafeNormal() * DeathImpulseForce;
				Impulse.Z += 80.0f; // 略微上抛，防止直接贴地滑动或粘连

				if (LastHitBoneName != NAME_None)
				{
					MeshComp->AddImpulseAtLocation(Impulse, LastHitLocation, LastHitBoneName);
				}
				else
				{
					MeshComp->AddImpulse(Impulse, NAME_None, true); // true = 忽略质量施加速度突变
				}
			}
		}
		else
		{
			// 播放死亡动画蒙太奇
			PlayAnimMontage(DeathMontage);
		}
	}

	// 10. 延时销毁 Actor（给布娃娃留出倒地稳定与特写展示时间）
	SetLifeSpan(CorpseLifeSpan);
}

void ALSEnemyBase::ApplyCorrosionReductionToKiller(AActor* Killer)
{
	if (!Killer) return;

	ALSCharacterBase* PlayerChar = Cast<ALSCharacterBase>(Killer);
	if (!PlayerChar && Killer->GetOwner())
	{
		PlayerChar = Cast<ALSCharacterBase>(Killer->GetOwner());
	}

	if (PlayerChar)
	{
		if (ALSPlayerController* PC = Cast<ALSPlayerController>(PlayerChar->GetController()))
		{
			if (ULSCorrosionComponent* CorrosionComp = PC->GetCorrosionComponent())
			{
				const float Reduction = EnemyDataAsset ? EnemyDataAsset->DroppedCorrosionReduction : 20.0f;
				CorrosionComp->ReduceCorrosion(Reduction);
			}
		}
	}
}

void ALSEnemyBase::SpawnEnergyParticles(AActor* Killer)
{
	const int32 ParticleCount = EnemyDataAsset ? EnemyDataAsset->DroppedParticleCount : 2;
	const float EnergyPerPart = EnemyDataAsset ? EnemyDataAsset->EnergyPerParticle : 6.0f;
	const FGameplayTag ParticleElement = EnemyDataAsset ? EnemyDataAsset->DroppedParticleElement : FGameplayTag();

	// 1. 注入能量给击杀者玩家小队
	if (Killer)
	{
		ALSCharacterBase* PlayerChar = Cast<ALSCharacterBase>(Killer);
		if (!PlayerChar && Killer->GetOwner())
		{
			PlayerChar = Cast<ALSCharacterBase>(Killer->GetOwner());
		}

		if (PlayerChar)
		{
			if (ULSEnergyComponent* EnergyComp = PlayerChar->GetEnergyComponent())
			{
				for (int32 i = 0; i < ParticleCount; ++i)
				{
					EnergyComp->CollectParticle(ParticleElement, EnergyPerPart);
				}
			}
		}
	}

	// 2. 视觉表现：若配置了特效资产则播放，未配置则不绘制任何大光球，保持战场写实纯净
	const FVector DropLocation = GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);

	if (EnergyDropNiagara)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), EnergyDropNiagara, DropLocation, GetActorRotation());
	}
	else if (EnergyDropEmitter)
	{
		UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), EnergyDropEmitter, DropLocation, GetActorRotation());
	}

	// 3. 屏幕单行击杀确认刷新（Key 2003 原地刷新，与 2000开火/2001命中/2002生命 组成完整打击闭环）
	if (GEngine && LSDebug::IsScreenDebugEnabled())
	{
#if WITH_EDITOR
		const FString DisplayName = GetActorLabel();
#else
		const FString DisplayName = GetName();
#endif
		const float TotalEnergy = ParticleCount * EnergyPerPart;
		GEngine->AddOnScreenDebugMessage(2003, 3.0f, FColor::Cyan,
			FString::Printf(TEXT("💀 [击杀确认] %s 已被消灭！获得能量微粒 (+%.0f) | 侵蚀度已净化"),
				*DisplayName, TotalEnergy));
	}
}

void ALSEnemyBase::TryPlayHitSound()
{
	if (!HitSound || bIsDead)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 冷却校验：避免高射速武器、霰弹多弹丸或持续伤害在同一时间窗口内反复叠音
	const double CurrentTime = World->GetTimeSeconds();
	if (LastHitSoundTime >= 0.0 && (CurrentTime - LastHitSoundTime) < static_cast<double>(HitSoundCooldown))
	{
		return;
	}

	LastHitSoundTime = CurrentTime;

	if (HasAuthority())
	{
		Multicast_PlayHitSound();
	}
	else if (GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, HitSound, GetActorLocation(), 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, EnemySoundAttenuation);
	}
}

void ALSEnemyBase::Multicast_PlayHitSound_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || !HitSound)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(this, HitSound, GetActorLocation(), 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, EnemySoundAttenuation);
}

void ALSEnemyBase::TriggerNonLethalHitFeedback(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName)
{
	if (!bEnableHitFeedback || bIsDead)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 受击反馈独立冷却：防止霰弹同帧多弹丸或极高射速武器在同一瞬间反复重置抽搐
	const double CurrentTime = World->GetTimeSeconds();
	if (LastHitFeedbackTime >= 0.0 && (CurrentTime - LastHitFeedbackTime) < static_cast<double>(HitFeedbackCooldown))
	{
		return;
	}

	LastHitFeedbackTime = CurrentTime;

	const FVector SafeDir = HitDirection.IsNearlyZero() ? -GetActorForwardVector() : HitDirection.GetSafeNormal();

	if (HasAuthority())
	{
		Multicast_PlayHitFeedback(HitLocation, SafeDir, HitBoneName);
	}
	else if (GetNetMode() != NM_DedicatedServer)
	{
		PlayLocalHitFeedback(HitLocation, SafeDir, HitBoneName);
	}
}

void ALSEnemyBase::Multicast_PlayHitFeedback_Implementation(const FVector_NetQuantize& HitLocation, const FVector_NetQuantizeNormal& HitDirection, FName HitBoneName)
{
	if (GetNetMode() == NM_DedicatedServer || bIsDead)
	{
		return;
	}

	PlayLocalHitFeedback(FVector(HitLocation), FVector(HitDirection), HitBoneName);
}

void ALSEnemyBase::PlayLocalHitFeedback(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName)
{
	if (bIsDead || !bEnableHitFeedback)
	{
		return;
	}

	StartHitFlash();
	StartPhysicalHitReact(HitLocation, HitDirection, HitBoneName);

	if ((bIsHitFlashing || bIsPhysicalHitReacting) && GetWorld())
	{
		if (!GetWorld()->GetTimerManager().IsTimerActive(HitFeedbackTimerHandle))
		{
			// 仅在受击还原窗口内启动高频插值定时器，还原完毕立即关闭，平时零 Tick 开销
			GetWorld()->GetTimerManager().SetTimer(HitFeedbackTimerHandle, this, &ALSEnemyBase::UpdateHitFeedback, 0.015f, true);
		}
	}
}

void ALSEnemyBase::EnsureFlashMaterialsCached()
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
		OverlayFlashMID = UMaterialInstanceDynamic::Create(HitFlashOverlayMaterial, this);
		return;
	}

	if (HitFlashColorParamName == NAME_None)
	{
		return;
	}

	const int32 NumMaterials = MeshComp->GetNumMaterials();
	CachedFlashMIDs.Reserve(NumMaterials);
	CachedOriginalFlashColors.Reserve(NumMaterials);
	CachedFlashColorParamValid.Reserve(NumMaterials);

	const FHashedMaterialParameterInfo ParamInfo(HitFlashColorParamName);
	for (int32 i = 0; i < NumMaterials; ++i)
	{
		UMaterialInstanceDynamic* MID = MeshComp->CreateAndSetMaterialInstanceDynamic(i);
		CachedFlashMIDs.Add(MID);

		FLinearColor OriginalColor = FLinearColor::White;
		const bool bHasParam = MID && MID->GetVectorParameterValue(ParamInfo, OriginalColor);
		CachedOriginalFlashColors.Add(OriginalColor);
		CachedFlashColorParamValid.Add(bHasParam);
	}
}

void ALSEnemyBase::StartHitFlash()
{
	if (!bEnableHitFlash || bIsDead || GetNetMode() == NM_DedicatedServer)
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

	if (HitFlashOverlayMaterial)
	{
		if (!OverlayFlashMID)
		{
			OverlayFlashMID = UMaterialInstanceDynamic::Create(HitFlashOverlayMaterial, this);
		}
		if (OverlayFlashMID)
		{
			if (HitFlashOverlayAlphaParamName != NAME_None)
			{
				OverlayFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, 1.0f);
			}
			MeshComp->SetOverlayMaterial(OverlayFlashMID);
		}
		else
		{
			MeshComp->SetOverlayMaterial(HitFlashOverlayMaterial);
		}
		bIsHitFlashing = true;
	}
	else if (HitFlashColorParamName != NAME_None)
	{
		bool bAppliedAny = false;
		for (int32 i = 0; i < CachedFlashMIDs.Num(); ++i)
		{
			if (CachedFlashColorParamValid.IsValidIndex(i) && CachedFlashColorParamValid[i] && CachedFlashMIDs[i])
			{
				CachedFlashMIDs[i]->SetVectorParameterValue(HitFlashColorParamName, HitFlashColor);
				bAppliedAny = true;
			}
		}
		bIsHitFlashing = bAppliedAny;
	}

	if (bIsHitFlashing)
	{
		HitFlashStartTime = World->GetTimeSeconds();
	}
}

void ALSEnemyBase::StartPhysicalHitReact(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName)
{
	if (!bEnablePhysicalHitReact || bIsDead || !PhysicalAnimationComponent || HitImpulseStrength <= 0.0f)
	{
		return;
	}

	const float ArmorScale = HasSuperArmor() ? SuperArmorImpulseMultiplier : 1.0f;
	if (ArmorScale <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	USkeletalMeshComponent* MeshComp = GetMesh();
	UWorld* World = GetWorld();
	if (!MeshComp || !World || !MeshComp->GetPhysicsAsset())
	{
		return;
	}

	if (MeshComp->GetBoneIndex(HitReactRootBoneName) == INDEX_NONE)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	if (LastPhysicalHitReactTime >= 0.0 && (CurrentTime - LastPhysicalHitReactTime) < static_cast<double>(HitPhysicsCooldown))
	{
		return;
	}

	if (!bIsPhysicalHitReacting)
	{
		MeshComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		MeshComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		MeshComp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		MeshComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
		MeshComp->SetAllBodiesBelowSimulatePhysics(HitReactRootBoneName, true, true);

		if (!bPhysicalAnimConfigured)
		{
			FPhysicalAnimationData PhysData;
			PhysData.bIsLocalSimulation = true;
			PhysData.OrientationStrength = PhysicalOrientationStrength;
			PhysData.AngularVelocityStrength = PhysicalAngularVelocityStrength;
			PhysData.PositionStrength = 0.0f;
			PhysData.VelocityStrength = 0.0f;
			PhysData.MaxLinearForce = 0.0f;
			PhysData.MaxAngularForce = PhysicalMaxAngularForce;

			PhysicalAnimationComponent->PrimaryComponentTick.TickGroup = TG_PrePhysics;
			PhysicalAnimationComponent->SetSkeletalMeshComponent(MeshComp);
			PhysicalAnimationComponent->ApplyPhysicalAnimationSettingsBelow(HitReactRootBoneName, PhysData, true);
			bPhysicalAnimConfigured = true;
		}

		PhysicalAnimationComponent->SetStrengthMultiplyer(1.0f);
		PhysicalAnimationComponent->SetComponentTickEnabled(true);

		// 若骨架当前帧 Pose 已就绪，同步刷新一次以立即生成 TargetActor 与电机约束，避免首帧无弹簧约束失稳
		if (MeshComp->GetSkeletalMeshAsset() &&
			MeshComp->GetBoneSpaceTransformsView().Num() == MeshComp->GetSkeletalMeshAsset()->GetRefSkeleton().GetNum())
		{
			PhysicalAnimationComponent->TickComponent(0.0f, LEVELTICK_All, nullptr);
		}
	}

	// 每次触发物理受击冲量前清除上半身残余惯性，防止连击或奔跑挥臂初速度叠加失控
	ResetUpperBodyPhysicsVelocities(MeshComp);

	MeshComp->SetAllBodiesBelowPhysicsBlendWeight(HitReactRootBoneName, HitPhysicsBlendWeight, false, true);
	MeshComp->WakeAllRigidBodies();

	FVector ImpulseDir = HitDirection.GetSafeNormal();
	if (ImpulseDir.IsNearlyZero())
	{
		ImpulseDir = -GetActorForwardVector();
	}
	ImpulseDir.Z += HitImpulseUpwardBias;
	ImpulseDir = ImpulseDir.GetSafeNormal();

	const FName TargetBone = ResolveHitReactionBoneName(MeshComp, HitLocation, HitBoneName);
	// 对头部与上臂做温和缩放，保留清晰撤肩/仰头幅度且不至于甩折关节
	float BoneImpulseScale = 1.0f;
	if (TargetBone == FName(TEXT("head")) || TargetBone == FName(TEXT("neck_01")))
	{
		BoneImpulseScale = 0.80f;
	}
	else if (TargetBone == FName(TEXT("upperarm_l")) || TargetBone == FName(TEXT("upperarm_r")))
	{
		BoneImpulseScale = 0.85f;
	}

	const FVector ImpulseVelocity = ImpulseDir * (HitImpulseStrength * ArmorScale * BoneImpulseScale);
	MeshComp->AddImpulse(ImpulseVelocity, TargetBone, true);

	LastPhysicalHitReactTime = CurrentTime;
	HitReactStartTime = CurrentTime;
	bIsPhysicalHitReacting = true;
}

void ALSEnemyBase::UpdateHitFeedback()
{
	UWorld* World = GetWorld();
	if (!World || bIsDead)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(HitFeedbackTimerHandle);
		}
		StopHitFlash();
		StopPhysicalHitReact();
		return;
	}

	const double Now = World->GetTimeSeconds();

	if (bIsHitFlashing)
	{
		const float Elapsed = static_cast<float>(Now - HitFlashStartTime);
		if (Elapsed >= HitFlashDuration || HitFlashDuration <= KINDA_SMALL_NUMBER)
		{
			StopHitFlash();
		}
		else
		{
			const float Alpha = 1.0f - FMath::Clamp(Elapsed / HitFlashDuration, 0.0f, 1.0f);
			if (HitFlashOverlayMaterial)
			{
				if (OverlayFlashMID && HitFlashOverlayAlphaParamName != NAME_None)
				{
					OverlayFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, Alpha);
				}
			}
			else if (HitFlashColorParamName != NAME_None)
			{
				for (int32 i = 0; i < CachedFlashMIDs.Num(); ++i)
				{
					if (CachedFlashColorParamValid.IsValidIndex(i) && CachedFlashColorParamValid[i] && CachedFlashMIDs[i])
					{
						const FLinearColor BlendedColor = FMath::Lerp(CachedOriginalFlashColors[i], HitFlashColor, Alpha);
						CachedFlashMIDs[i]->SetVectorParameterValue(HitFlashColorParamName, BlendedColor);
					}
				}
			}
		}
	}

	if (bIsPhysicalHitReacting)
	{
		const float Elapsed = static_cast<float>(Now - HitReactStartTime);
		if (Elapsed >= HitPhysicsDuration || HitPhysicsDuration <= KINDA_SMALL_NUMBER)
		{
			StopPhysicalHitReact();
		}
		else if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			const float Progress = FMath::Clamp(Elapsed / HitPhysicsDuration, 0.0f, 1.0f);
			// 前 25% 窗口保持峰值混合权重让物理摆幅完整打出来，随后平滑 EaseInOut 归零回到奔跑动画
			const float DecayAlpha = FMath::Clamp((Progress - 0.25f) / 0.75f, 0.0f, 1.0f);
			const float CurrentWeight = FMath::InterpEaseInOut(HitPhysicsBlendWeight, 0.0f, DecayAlpha, 2.0f);
			MeshComp->SetAllBodiesBelowPhysicsBlendWeight(HitReactRootBoneName, CurrentWeight, false, true);
		}
	}

	if (!bIsHitFlashing && !bIsPhysicalHitReacting)
	{
		World->GetTimerManager().ClearTimer(HitFeedbackTimerHandle);
	}
}

void ALSEnemyBase::StopHitFlash()
{
	bIsHitFlashing = false;

	USkeletalMeshComponent* MeshComp = GetMesh();
	if (!MeshComp)
	{
		return;
	}

	if (HitFlashOverlayMaterial)
	{
		if (OverlayFlashMID && HitFlashOverlayAlphaParamName != NAME_None)
		{
			OverlayFlashMID->SetScalarParameterValue(HitFlashOverlayAlphaParamName, 0.0f);
		}
		MeshComp->SetOverlayMaterial(nullptr);
	}
	else if (HitFlashColorParamName != NAME_None)
	{
		for (int32 i = 0; i < CachedFlashMIDs.Num(); ++i)
		{
			if (CachedFlashColorParamValid.IsValidIndex(i) && CachedFlashColorParamValid[i] && CachedFlashMIDs[i])
			{
				CachedFlashMIDs[i]->SetVectorParameterValue(HitFlashColorParamName, CachedOriginalFlashColors[i]);
			}
		}
	}
}

void ALSEnemyBase::ApplyTelegraphTint(const FLinearColor& TintColor, float BlendAlpha)
{
	if (bIsDead || GetNetMode() == NM_DedicatedServer || bIsHitFlashing)
	{
		return;
	}

	EnsureFlashMaterialsCached();
	if (HitFlashColorParamName == NAME_None)
	{
		return;
	}

	const float ClampedAlpha = FMath::Clamp(BlendAlpha, 0.0f, 1.0f);
	for (int32 i = 0; i < CachedFlashMIDs.Num(); ++i)
	{
		if (CachedFlashColorParamValid.IsValidIndex(i) && CachedFlashColorParamValid[i] && CachedFlashMIDs[i])
		{
			const FLinearColor BlendedColor = FMath::Lerp(CachedOriginalFlashColors[i], TintColor, ClampedAlpha);
			CachedFlashMIDs[i]->SetVectorParameterValue(HitFlashColorParamName, BlendedColor);
		}
	}
}

void ALSEnemyBase::ClearTelegraphTint()
{
	if (GetNetMode() == NM_DedicatedServer || bIsHitFlashing || HitFlashColorParamName == NAME_None)
	{
		return;
	}

	for (int32 i = 0; i < CachedFlashMIDs.Num(); ++i)
	{
		if (CachedFlashColorParamValid.IsValidIndex(i) && CachedFlashColorParamValid[i] && CachedFlashMIDs[i])
		{
			CachedFlashMIDs[i]->SetVectorParameterValue(HitFlashColorParamName, CachedOriginalFlashColors[i]);
		}
	}
}

void ALSEnemyBase::StopPhysicalHitReact()
{
	bIsPhysicalHitReacting = false;

	if (PhysicalAnimationComponent)
	{
		// 关闭电机强度与 Tick 并释放 TargetActor/约束，避免下次怪物位移到新坐标后再受击时产生跨帧强拉畸变
		PhysicalAnimationComponent->SetStrengthMultiplyer(0.0f);
		PhysicalAnimationComponent->SetComponentTickEnabled(false);
		PhysicalAnimationComponent->SetSkeletalMeshComponent(nullptr);
	}
	bPhysicalAnimConfigured = false;

	if (!bIsDead)
	{
		if (USkeletalMeshComponent* MeshComp = GetMesh())
		{
			if (MeshComp->GetBoneIndex(HitReactRootBoneName) != INDEX_NONE)
			{
				MeshComp->SetAllBodiesBelowPhysicsBlendWeight(HitReactRootBoneName, 0.0f, false, true);
				MeshComp->SetAllBodiesBelowSimulatePhysics(HitReactRootBoneName, false, true);
			}
		}
	}
}

void ALSEnemyBase::ResetUpperBodyPhysicsVelocities(USkeletalMeshComponent* MeshComp) const
{
	if (!MeshComp || MeshComp->GetBoneIndex(HitReactRootBoneName) == INDEX_NONE)
	{
		return;
	}

	const FVector BaseLinearVel = GetVelocity();
	MeshComp->ForEachBodyBelow(HitReactRootBoneName, true, false, [&BaseLinearVel](FBodyInstance* BodyInst)
	{
		if (BodyInst && BodyInst->bSimulatePhysics && BodyInst->IsValidBodyInstance())
		{
			// 线速度对齐角色当前整体移动速度，避免把奔跑中的上半身拽回零速；只清空异常旋转角速度
			BodyInst->SetLinearVelocity(BaseLinearVel, false, false);
			BodyInst->SetAngularVelocityInRadians(FVector::ZeroVector, false, false);
		}
	});
}

FName ALSEnemyBase::ResolveHitReactionBoneName(USkeletalMeshComponent* MeshComp, const FVector& HitLocation, FName HitBoneName) const
{
	if (!MeshComp || !MeshComp->GetSkeletalMeshAsset() || !MeshComp->GetPhysicsAsset())
	{
		return HitReactFallbackBoneName;
	}

	const UPhysicsAsset* PhysAsset = MeshComp->GetPhysicsAsset();
	const FReferenceSkeleton& RefSkeleton = MeshComp->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 RootBoneIndex = RefSkeleton.FindBoneIndex(HitReactRootBoneName);
	if (RootBoneIndex == INDEX_NONE)
	{
		return HitReactFallbackBoneName;
	}

	auto ResolveValidUpperBodyBone = [&](FName CandidateName) -> FName
	{
		// 击中手掌/前臂/锁骨等轻盈末梢骨骼时向上归并到上臂或上胸骨，避免整条手臂甩鞭式抽搐
		auto NormalizeExtremityBone = [&](FName InBone) -> FName
		{
			if (InBone == FName(TEXT("hand_l")) || InBone == FName(TEXT("lowerarm_l")) || InBone == FName(TEXT("clavicle_l")))
			{
				const FName UpperArmL(TEXT("upperarm_l"));
				if (PhysAsset->FindBodyIndex(UpperArmL) != INDEX_NONE)
				{
					return UpperArmL;
				}
			}
			else if (InBone == FName(TEXT("hand_r")) || InBone == FName(TEXT("lowerarm_r")) || InBone == FName(TEXT("clavicle_r")))
			{
				const FName UpperArmR(TEXT("upperarm_r"));
				if (PhysAsset->FindBodyIndex(UpperArmR) != INDEX_NONE)
				{
					return UpperArmR;
				}
			}
			return InBone;
		};

		int32 BoneIndex = RefSkeleton.FindBoneIndex(CandidateName);
		while (BoneIndex != INDEX_NONE)
		{
			const bool bIsAtOrBelowRoot = (BoneIndex == RootBoneIndex) || RefSkeleton.BoneIsChildOf(BoneIndex, RootBoneIndex);
			if (!bIsAtOrBelowRoot)
			{
				return NAME_None;
			}

			const FName CurrentName = RefSkeleton.GetBoneName(BoneIndex);
			if (PhysAsset->FindBodyIndex(CurrentName) != INDEX_NONE)
			{
				return NormalizeExtremityBone(CurrentName);
			}

			if (BoneIndex == RootBoneIndex)
			{
				break;
			}
			BoneIndex = RefSkeleton.GetParentIndex(BoneIndex);
		}
		return NAME_None;
	};

	// 1. 若射线直接命中骨骼（例如霰弹复杂追踪或头骨擦边），优先向上匹配最近的模拟刚体骨骼
	if (HitBoneName != NAME_None)
	{
		const FName ResolvedFromHit = ResolveValidUpperBodyBone(HitBoneName);
		if (ResolvedFromHit != NAME_None)
		{
			return ResolvedFromHit;
		}
	}

	// 2. 若射线被胶囊体截胡导致 BoneName 为 None，根据命中点反查最近的带物理体骨骼（打头位置就甩头、打肩位置就耸肩）
	if (!HitLocation.IsNearlyZero())
	{
		const FName ClosestPhysBone = MeshComp->FindClosestBone(HitLocation, nullptr, 0.0f, true);
		if (ClosestPhysBone != NAME_None)
		{
			const FName ResolvedFromLoc = ResolveValidUpperBodyBone(ClosestPhysBone);
			if (ResolvedFromLoc != NAME_None)
			{
				return ResolvedFromLoc;
			}
		}
	}

	// 3. 命中腿部或极端情况时回退至躯干胸腔骨骼（保持下半身腿部奔跑绝对稳定）
	if (PhysAsset->FindBodyIndex(HitReactFallbackBoneName) != INDEX_NONE)
	{
		return HitReactFallbackBoneName;
	}
	return HitReactRootBoneName;
}