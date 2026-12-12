#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameplayTagContainer.h"
#include "Core/LSTypes.h"
#include "Core/LSInteractableInterface.h"
#include "Engine/NetSerialization.h"
#include "LSEnemyBase.generated.h"

class ULSHealthComponent;
class ULSElementComponent;
class ULSShieldComponent;
class ULSThreatComponent;
class ULSEnemyDataAsset;
class UPhysicalAnimationComponent;
class UAnimMontage;
class UNiagaraSystem;
class USoundBase;
class USoundAttenuation;
class UParticleSystem;
class UWidgetComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

//处决广播
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLSXenoBladeExecuted, AActor*, Victim, AActor*, Executioner, float, DamageDealt);

/**
 * 敌人角色基类 (ALSEnemyBase)
 * 挂载四大专职组件，由数据资产驱动属性与抗性，支持霸体与死亡结算
 */
UCLASS()
class LUMI_SPARK_API ALSEnemyBase : public ACharacter, public ILSInteractableInterface
{
	GENERATED_BODY()

public:
	ALSEnemyBase();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

	// ILSInteractableInterface 交互接口实现
	virtual bool CanInteract(AActor* Interactor) const override;
	virtual FText GetInteractPrompt(AActor* Interactor) const override;
	virtual float GetInteractDuration(AActor* Interactor) const override { return 0.0f; } // 单击瞬发处决
	virtual void OnInteractComplete(AActor* Interactor) override;
	
	// 异体刃背后处决核心业务
	/**
	 * 执行异体刃背后刺杀
	 * 瞬碎目标全层元素护盾，并扣减 75% 最大生命
	 */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Execution")
	virtual bool ExecuteXenoBlade(AActor* Interactor);
	
	// 组件访问器
	FORCEINLINE ULSHealthComponent* GetHealthComponent() const { return HealthComponent; }
	FORCEINLINE ULSElementComponent* GetElementComponent() const { return ElementComponent; }
	FORCEINLINE ULSShieldComponent* GetShieldComponent() const { return ShieldComponent; }
	FORCEINLINE ULSThreatComponent* GetThreatComponent() const { return ThreatComponent; }
	FORCEINLINE ULSEnemyDataAsset* GetEnemyDataAsset() const { return EnemyDataAsset; }

	// 霸体状态查询
	UFUNCTION(BlueprintPure, Category = "Enemy|State")
	bool HasSuperArmor() const { return ActiveGameplayTags.HasTag(LSTags::TAG_State_SuperArmor); }

	// 减速状态查询
	UFUNCTION(BlueprintPure, Category = "Enemy|State")
	bool IsSlowed() const { return ActiveGameplayTags.HasTag(LSTags::TAG_State_Slowed); }

	// 死亡状态查询
	UFUNCTION(BlueprintPure, Category = "Enemy|State")
	bool IsDead() const { return bIsDead; }

	// 移速切换（巡逻慢走 / 交火快跑，保留当前减速与外部倍率）
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void SetCombatMovementSpeed(bool bInCombat);

	// 设置外部移速倍率（如 Boss 阶段狂暴增速）
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void SetExternalSpeedMultiplier(float NewMultiplier);

	// 施加受击减速（仅服务端权威执行，传入负值则自动读取 DataAsset 或默认参数）
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void ApplyHitSlow(float OverrideMultiplier = -1.0f, float OverrideDuration = -1.0f);

	// 施加元素领域减速（如霜原领域，独立计时通道避免与子弹受击减速互相覆盖）
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void ApplyFieldSlow(float SlowMultiplier, float Duration);

	// 立即清除受击减速
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void ClearHitSlow();

	// 立即清除领域减速
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void ClearFieldSlow();

	// 获取当前实际生效的最大移动速度
	UFUNCTION(BlueprintPure, Category = "Enemy|Movement")
	float GetEffectiveMoveSpeed() const;

	// 死亡回调
	UFUNCTION(BlueprintCallable, Category = "Enemy|LifeCycle")
	virtual void OnDeath(AActor* Killer);

	// ─── AI 通用近战/攻击扩展接口（供 AIController 与行为树统一调用） ───
	UFUNCTION(BlueprintPure, Category = "Enemy|Combat")
	virtual bool IsAttackInProgress() const { return false; }

	UFUNCTION(BlueprintPure, Category = "Enemy|Combat")
	virtual float GetPreferredAttackRange() const { return 120.0f; }

	UFUNCTION(BlueprintPure, Category = "Enemy|Combat")
	virtual bool CanAttackTarget(const AActor* Target) const { return false; }

	UFUNCTION(BlueprintCallable, Category = "Enemy|Combat")
	virtual bool TryStartAttack(AActor* Target) { return false; }
	
	// 处决广播委托
	UPROPERTY(BlueprintAssignable, Category = "Enemy|Events")
	FOnLSXenoBladeExecuted OnXenoBladeExecuted;

protected:
	// 死亡广播掉落元素能量微粒给玩家小队
	virtual void SpawnEnergyParticles(AActor* Killer);

	// 响应生命组件广播的 OnDeath
	UFUNCTION()
	void HandleHealthComponentDeath();

	// 响应生命组件广播更新头顶血条
	UFUNCTION()
	void HandleHealthChanged(float CurrentHealth, float MaxHealth, bool bIsDamage);

	// 响应元素组件广播更新头顶元素附着徽章
	UFUNCTION()
	void HandleAuraChanged(const TArray<FGameplayTag>& ActiveElements);

	// 从伤害来源与控制器链中解析真正的战斗施加者 Pawn（避免将武器/投射物/领域写入仇恨表）
	AActor* ResolveCombatInstigatorActor(AActor* DamageCauser, AController* EventInstigator) const;

	// 从伤害来源解析本次受击元素标签（供护盾克制倍率与抗性判定使用）
	FGameplayTag ResolveDamageElementTag(AActor* DamageCauser) const;

	// 尝试播放受击音效（内部执行冷却校验与网络多播）
	void TryPlayHitSound();

	// 多播播放受击音效（确保联机主机与客户端同步听到 3D 受击音效）
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayHitSound();

	// 触发非致死受击反馈（校验反馈冷却后，向全端多播物理冲击与材质闪白）
	void TriggerNonLethalHitFeedback(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName);

	// 多播非致死受击视效与局部物理脉冲
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayHitFeedback(const FVector_NetQuantize& HitLocation, const FVector_NetQuantizeNormal& HitDirection, FName HitBoneName);

	// 本地执行受击闪白与局部物理受击表现
	void PlayLocalHitFeedback(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName);
	void StartHitFlash();
	void StartPhysicalHitReact(const FVector& HitLocation, const FVector& HitDirection, FName HitBoneName);
	void UpdateHitFeedback();
	void StopHitFlash();
	void StopPhysicalHitReact();
	void ResetUpperBodyPhysicsVelocities(USkeletalMeshComponent* MeshComp) const;
	void EnsureFlashMaterialsCached();
	void ApplyTelegraphTint(const FLinearColor& TintColor, float BlendAlpha);
	void ClearTelegraphTint();
	FName ResolveHitReactionBoneName(USkeletalMeshComponent* MeshComp, const FVector& HitLocation, FName HitBoneName) const;

	// 根据基础战斗移速、外部倍率与受击/领域减速统一汇算并刷新 CharacterMovement->MaxWalkSpeed
	void UpdateMovementSpeed();

	// 计算考虑霸体抗性后的最终减速倍率
	float ComputeEffectiveSlowMultiplier(float RawSlowMultiplier) const;

	// 通用减速通道写入与清理辅助（避免受击减速与领域减速逻辑重复）
	void ApplySlowChannel(float& ChannelMultiplier, FTimerHandle& TimerHandle, FTimerDelegate ClearCallback, float RawMultiplier, float Duration);
	void ClearSlowChannel(float& ChannelMultiplier, FTimerHandle& TimerHandle);

	UFUNCTION()
	void OnRep_MovementSpeedState();
	
	// ─── 专职战斗组件 ───
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULSHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULSElementComponent> ElementComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULSShieldComponent> ShieldComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<ULSThreatComponent> ThreatComponent;

	/** 局部物理受击动画驱动组件（仅在受击瞬间激活上半身物理弹簧，避免干扰正常追击移动） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPhysicalAnimationComponent> PhysicalAnimationComponent;

	// ─── 敌人头顶血条组件 ───
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UWidgetComponent> HealthBarComponent;

	// 头顶血条相对胶囊体顶部的竖直抬升偏移（厘米）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Enemy|HealthBar", meta = (ClampMin = "0.0"))
	float HealthBarHeadClearance = 28.0f;

	// 是否自动按头顶控件期望尺寸自适应绘制（开启后上方元素标显现时自动向上延展，不会裁切或挤压绿血条）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Enemy|HealthBar")
	bool bHealthBarUseDesiredSize = true;

	// 头顶血条屏幕空间绘制宽高（仅当 bHealthBarUseDesiredSize 为 false 时生效）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Enemy|HealthBar", meta = (EditCondition = "!bHealthBarUseDesiredSize"))
	FVector2D HealthBarDrawSize = FVector2D(124.0f, 36.0f);

	// ─── 配置与状态 ───
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Config")
	TObjectPtr<ULSEnemyDataAsset> EnemyDataAsset;

	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "Enemy|State")
	FGameplayTagContainer ActiveGameplayTags;

	// 缓存的元素抗性表
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Stats")
	TMap<FGameplayTag, float> CachedResistances;
	
	// 是否允许被异体刃背后处决（精英怪默认允许，特定巨型首领可置 false）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Execution")
	bool bAllowBackstabExecution = true;
	
	// 处决伤害削减比例（默认 0.75 即 75% 最大生命）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Execution")
	float BackstabDamageRatio = 0.75f;
	
	// 处决最大距离（厘米，默认 230cm 约 2.3 米）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Execution")
	float BackstabMaxDistance = 230.0f;

	// ─── 死亡与布娃娃表现 ───
	/** 是否优先采用物理布娃娃（Ragdoll）倒地，若为 false 且配置了 DeathMontage 则播放死亡蒙太奇 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Death")
	bool bUseRagdollDeath = true;

	/** 死亡动画蒙太奇（当 bUseRagdollDeath 为 false 或备选时播放） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Death")
	TObjectPtr<UAnimMontage> DeathMontage;

	/** 致命一击赋予布娃娃的物理冲量初速度（cm/s，推荐 350~600，赋予子弹击杀动量） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Death", meta = (ClampMin = "0.0"))
	float DeathImpulseForce = 450.0f;

	/** 尸体在场景中保留的时间（秒，默认 5 秒后清理 Actor） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Death", meta = (ClampMin = "1.0"))
	float CorpseLifeSpan = 5.0f;

	// ─── 音效表现 ───
	/** 受击音效（敌人受到非致死伤害时播放，带冷却防止连射鬼畜） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Audio")
	TObjectPtr<USoundBase> HitSound;

	/** 受击音效冷却时间（秒，默认 0.35 秒；防止高射速武器或霰弹单发多弹丸连续触发） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Audio", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float HitSoundCooldown = 0.35f;

	/** 敌人音效 3D 空间衰减配置（留空则自动加载项目 ATT_Default） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Audio")
	TObjectPtr<USoundAttenuation> EnemySoundAttenuation;

	// ─── 非致死受击反馈（局部物理受击 + 材质闪白） ───
	/** 是否开启非致死受击视觉与物理反馈总开关 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback")
	bool bEnableHitFeedback = true;

	/** 受击反馈触发冷却（秒，默认 0.09 秒；防止霰弹单发多弹丸同帧叠爆鬼畜） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float HitFeedbackCooldown = 0.09f;

	/** 是否启用基于 PhysicalAnimationComponent 的上半身局部物理受击抽搐 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics")
	bool bEnablePhysicalHitReact = true;

	/** 局部物理激活起始骨骼（默认 spine_01，保持 pelvis 与双腿继续正常跑动不滑步） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics")
	FName HitReactRootBoneName = FName(TEXT("spine_01"));

	/** 当命中射线被胶囊体拦截或打到腿部时使用的默认上半身受力骨骼 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics")
	FName HitReactFallbackBoneName = FName(TEXT("spine_02"));

	/** 局部物理受击响应触发冷却（秒，默认 0.14 秒；与视觉闪白分离，步枪 0.10s 连射下按节奏每隔一发触发一次后仰而不连续叠爆） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float HitPhysicsCooldown = 0.14f;

	/** 受击瞬间施加给受力骨骼的速度冲量（cm/s，忽略骨骼质量以保持各部位受力一致） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float HitImpulseStrength = 340.0f;

	/** 受击冲量附加竖直仰角偏移系数（赋予胸/肩中弹时更明显的一震与仰头感） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitImpulseUpwardBias = 0.16f;

	/** 霸体状态（Elite/Boss）下物理受击冲量缩放倍率（0 表示霸体完全不晃，0.25 保留轻微震颤） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SuperArmorImpulseMultiplier = 0.25f;

	/** 局部物理受击从峰值混合权重平滑回正的总持续时间（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.05", UIMin = "0.05"))
	float HitPhysicsDuration = 0.24f;

	/** 受击瞬间物理动画混合权重峰值（0~1，保留部分动画约束的同时保证明显的受击偏移表现） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitPhysicsBlendWeight = 0.68f;

	/** 物理弹簧姿态恢复刚度（越大回弹越快越硬朗，越小越绵软） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "10.0"))
	float PhysicalOrientationStrength = 850.0f;

	/** 物理弹簧角速度阻尼（抑制回弹时的余震颤抖） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0"))
	float PhysicalAngularVelocityStrength = 85.0f;

	/** 物理弹簧最大力矩限制（防止极限角偏移时电机产生无限大力矩爆弹；0 表示不限制） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Physics", meta = (ClampMin = "0.0"))
	float PhysicalMaxAngularForce = 2500.0f;

	/** 是否启用受击瞬间材质闪白 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash")
	bool bEnableHitFlash = true;

	/** 可选：UE5 原生覆盖闪白材质（SetOverlayMaterial，不修改原模型材质；留空则自动改用动态材质实例驱动 BaseColor 闪白） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash")
	TObjectPtr<UMaterialInterface> HitFlashOverlayMaterial;

	/** 若配置了 HitFlashOverlayMaterial，可选驱动其中渐隐权重的标量参数名 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash")
	FName HitFlashOverlayAlphaParamName = FName(TEXT("HitFlashAlpha"));

	/** 未配置 OverlayMaterial 时，动态材质实例回退驱动的向量参数名（适配 M_AnimMan_Default 的 BaseColor） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash")
	FName HitFlashColorParamName = FName(TEXT("BaseColor"));

	/** 受击闪白目标颜色（可在 BP_Enemy 中按敌人或属性调整，如高亮纯白或微红） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash")
	FLinearColor HitFlashColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);

	/** 受击材质闪白持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|HitFeedback|Flash", meta = (ClampMin = "0.02", UIMin = "0.02"))
	float HitFlashDuration = 0.10f;

	/** 死亡音效（击杀倒地时播放） */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Death")
	TObjectPtr<USoundBase> DeathSound;

	// ─── 移动速度兜底配置（未配置 EnemyDataAsset 时生效；配置了资产则优先使用资产数值） ───
	/** 未配置数据资产时的默认巡逻行走速度（cm/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement", meta = (ClampMin = "0.0"))
	float DefaultPatrolWalkSpeed = 200.0f;

	/** 未配置数据资产时的默认战斗追击奔跑速度（cm/s） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement", meta = (ClampMin = "0.0"))
	float DefaultCombatRunSpeed = 460.0f;

	// ─── 受击减速兜底配置（当未配置 EnemyDataAsset 时生效） ───
	/** 未配置数据资产时是否开启受击减速 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement|HitSlow")
	bool bEnableHitSlowFallback = true;

	/** 未配置数据资产时的默认受击减速倍率（0.65 表示减速 35%） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement|HitSlow", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float DefaultHitSlowMultiplier = 0.65f;

	/** 未配置数据资产时的默认受击减速时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement|HitSlow", meta = (ClampMin = "0.05"))
	float DefaultHitSlowDuration = 0.8f;

	/** 未配置数据资产时的默认霸体减速抗性（0.5 表示霸体使减速幅度减半，1.0 表示完全免疫） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement|HitSlow", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DefaultSuperArmorSlowResistance = 0.5f;

	/** 任何减速生效时的最低保底移动速度（cm/s，防止多重减速把怪物彻底定死） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement|HitSlow", meta = (ClampMin = "50.0"))
	float MinSlowedMoveSpeed = 100.0f;

	/** 能量微粒掉落 Niagara 特效（在怪物体表/击杀位置迸发） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Drops")
	TObjectPtr<UNiagaraSystem> EnergyDropNiagara;

	/** 能量微粒掉落 Cascade 粒子特效（兼容传统粒子发射器） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy|Drops")
	TObjectPtr<UParticleSystem> EnergyDropEmitter;

	bool bIsDead = false;

	// 记录最后攻击该怪物的施加者（用于击杀判定与侵蚀度结算）
	UPROPERTY()
	TWeakObjectPtr<AActor> LastDamageCauser;

	UPROPERTY()
	TWeakObjectPtr<AController> LastDamageInstigator;

	// 记录最后一次受击的物理特征（用于致命一击布娃娃继承射击动量）
	FVector LastHitLocation = FVector::ZeroVector;
	FVector LastHitDirection = FVector::ZeroVector;
	FName LastHitBoneName = NAME_None;

	// 上次播放受击音效的世界时间（负值确保首次受击必然发声）
	double LastHitSoundTime = -1.0;

	// 受击反馈运行时状态（闪白材质缓存与物理混合计时器）
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CachedFlashMIDs;

	TArray<FLinearColor> CachedOriginalFlashColors;
	TArray<bool> CachedFlashColorParamValid;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OverlayFlashMID;

	FTimerHandle HitFeedbackTimerHandle;
	double LastHitFeedbackTime = -1.0;
	double LastPhysicalHitReactTime = -1.0;
	double HitFlashStartTime = -1.0;
	double HitReactStartTime = -1.0;
	bool bIsHitFlashing = false;
	bool bIsPhysicalHitReacting = false;
	bool bPhysicalAnimConfigured = false;
	bool bHasCachedFlashMaterials = false;

	// 移动速度状态（基础状态与减速通道分离，同步给客户端保持动作/查询一致）
	UPROPERTY(ReplicatedUsing = OnRep_MovementSpeedState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Movement")
	bool bIsInCombat = false;

	UPROPERTY(ReplicatedUsing = OnRep_MovementSpeedState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Movement")
	float ExternalSpeedMultiplier = 1.0f;

	UPROPERTY(ReplicatedUsing = OnRep_MovementSpeedState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Movement")
	float ActiveHitSlowMultiplier = 1.0f;

	UPROPERTY(ReplicatedUsing = OnRep_MovementSpeedState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Enemy|Movement")
	float ActiveFieldSlowMultiplier = 1.0f;

	FTimerHandle HitSlowTimerHandle;
	FTimerHandle FieldSlowTimerHandle;

	void ApplyCorrosionReductionToKiller(AActor* Killer);
};