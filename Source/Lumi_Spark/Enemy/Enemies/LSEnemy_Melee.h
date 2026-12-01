#pragma once

#include "CoreMinimal.h"
#include "Enemy/LSEnemyBase.h"
#include "Engine/NetSerialization.h"
#include "LSEnemy_Melee.generated.h"

class UAnimMontage;
class UCameraShakeBase;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLSMeleeAttackInterrupted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSMeleeAttackHit, AActor*, HitTarget, float, DamageDealt);

/**
 * 近战冲锋兵 (ALSEnemy_Melee)
 * 支持蓄力前摇破招、Montage 动画槽位扩展以及无动作资产时的前扑/警示染色保底攻击
 */
UCLASS()
class LUMI_SPARK_API ALSEnemy_Melee : public ALSEnemyBase
{
	GENERATED_BODY()

public:
	ALSEnemy_Melee();

	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	virtual void OnDeath(AActor* Killer) override;

	// ─── ALSEnemyBase 通用战斗接口实现 ───
	virtual bool IsAttackInProgress() const override { return bIsWindingUp || bIsLungingStrike || bIsRecovering || bIsStaggered; }
	virtual float GetPreferredAttackRange() const override { return MeleeAttackRange; }
	virtual bool CanAttackTarget(const AActor* Target) const override;
	virtual bool TryStartAttack(AActor* Target) override;

	// 开始近战蓄力前摇
	UFUNCTION(BlueprintCallable, Category = "Enemy|Melee")
	void StartChargeAttack(AActor* Target);

	// 强制打断蓄力
	UFUNCTION(BlueprintCallable, Category = "Enemy|Melee")
	void InterruptAttack();

	// 蓝图表现扩展事件（供挂接额外粒子或提示 UI）
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Melee|Events")
	void OnMeleeWindupStarted(AActor* Target);

	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy|Melee|Events")
	void OnMeleeStrikeExecuted(AActor* Target, bool bDidHit);

	UPROPERTY(BlueprintAssignable, Category = "Enemy|Melee|Events")
	FOnLSMeleeAttackInterrupted OnAttackInterrupted;

	UPROPERTY(BlueprintAssignable, Category = "Enemy|Melee|Events")
	FOnLSMeleeAttackHit OnMeleeAttackHit;

protected:
	// 前摇结束 -> 触发前扑（无 Montage 时）并排程打击判定
	void HandleWindupFinished();

	// 执行近战命中范围与扇区校验并扣血
	void ExecuteMeleeStrike();

	// 启动收招锁定、冷却与清理硬直
	void StartAttackRecovery();
	void FinishAttackRecovery();
	void StartAttackCooldown();
	void FinishAttackCooldown();
	void FinishStagger();

	// 水平转向对准目标
	void FaceTargetYaw(const AActor* Target);

	// 清除所有近战阶段定时器并重置状态
	void ClearAllMeleeTimers();

	// 多播前摇与出招视听表现
	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayWindupFX();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_EndWindupFX(bool bWasInterrupted);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayStrikeSwingFX();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_EndAttackRecoveryFX();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayHitImpactFX(const FVector_NetQuantize& ImpactLocation);

protected:
	// ─── 核心近战数值（全部开放于蓝图面板自由调优） ───
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "1.0"))
	float MeleeDamage = 45.0f;

	// 触发起手前摇的水平距离阈值（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "50.0"))
	float MeleeAttackRange = 210.0f;

	// 前扑/挥击落地判定有效距离（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "60.0"))
	float MeleeStrikeRange = 250.0f;

	// 允许近战起手与命中的最大竖直高差（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "30.0"))
	float MeleeMaxHeightDiff = 130.0f;

	// 命中判定前方扇区点积阈值（-0.1 约等于正前方 190° 扇形，绕后闪避可躲开）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MeleeStrikeMinForwardDot = -0.1f;

	// 蓄力前摇时长（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "0.1"))
	float ChargeWindupDuration = 0.75f;

	// 单次攻击结束后的冷却时间（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "0.1"))
	float AttackCooldown = 1.35f;

	// ─── 攻击收招后摇锁定（防止动作后半段还没播完 AI 就开跑导致滑步） ───
	// 挥爪判定结算后继续站定收招的时长（秒）；设为 0 表示打击完立刻恢复追击移动（适合上下身分离动作）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Recovery", meta = (ClampMin = "0.0"))
	float AttackRecoveryDuration = 0.55f;

	// 收招锁定结束、准备恢复奔跑追击时是否平滑淡出尚未播完的攻击蒙太奇尾帧（防止全身蒙太奇盖住下半身迈步）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Recovery")
	bool bBlendOutAttackMontageOnRecoveryEnd = true;

	// 攻击蒙太奇从收招状态切回 Locomotion 的平滑混出时间（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Recovery", meta = (ClampMin = "0.05", EditCondition = "bBlendOutAttackMontageOnRecoveryEnd"))
	float AttackMontageBlendOutTime = 0.22f;

	// 蓄力期间受到单次 >= 该阈值伤害时触发打断破招
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "1.0"))
	float InterruptDamageThreshold = 50.0f;

	// 被破招打断后的踉跄硬直时长（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee", meta = (ClampMin = "0.1"))
	float StaggerDuration = 0.80f;

	// ─── 无动画资产时的前扑与视觉提示保底配置 ───
	// 是否仅在未配置 MeleeAttackMontage 时启用物理前扑（关闭则无论有无 Montage 都叠加前扑冲量）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Lunge")
	bool bLungeOnlyWithoutMontage = true;

	// 物理前扑水平初速度（cm/s）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Lunge", meta = (ClampMin = "0.0"))
	float LungeForwardSpeed = 520.0f;

	// 物理前扑轻微上抬速度（cm/s，减轻地面摩擦阻滞）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Lunge", meta = (ClampMin = "0.0"))
	float LungeUpwardBoost = 110.0f;

	// 前扑起跳后延迟多少秒执行伤害判定（让玩家能看到扑击动作再受击）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Lunge", meta = (ClampMin = "0.0"))
	float LungeHitDelay = 0.16f;

	// 命中玩家时施加的轻度水平击退冲量（0 表示不击退）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Lunge", meta = (ClampMin = "0.0"))
	float StrikeKnockbackStrength = 240.0f;

	// 前摇蓄力期间是否开启模型警示染色（无挥拳动作资产时方便玩家识破出招前摇）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Telegraph")
	bool bEnableWindupColorTelegraph = true;

	// 前摇警示染色目标颜色
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Telegraph")
	FLinearColor WindupTelegraphColor = FLinearColor(1.0f, 0.28f, 0.06f, 1.0f);

	// 前摇警示染色混合权重（0~1）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Melee|Telegraph", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindupTelegraphAlpha = 0.72f;

	// ─── 预留动作蒙太奇与视听反馈槽位（编辑器直接装配） ───
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Animation")
	TObjectPtr<UAnimMontage> MeleeAttackMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Animation", meta = (ClampMin = "0.1"))
	float MeleeAttackMontagePlayRate = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Animation")
	TObjectPtr<UAnimMontage> MeleeInterruptMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Audio")
	TObjectPtr<USoundBase> WindupSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Audio")
	TObjectPtr<USoundBase> AttackSwingSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Audio")
	TObjectPtr<USoundBase> AttackHitSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Effects")
	TSubclassOf<UCameraShakeBase> StrikeCameraShakeClass;

private:
	bool bIsWindingUp = false;
	bool bIsLungingStrike = false;
	bool bIsRecovering = false;
	bool bIsStaggered = false;
	bool bIsOnAttackCooldown = false;

	FTimerHandle WindupTimerHandle;
	FTimerHandle StrikeTimerHandle;
	FTimerHandle RecoveryTimerHandle;
	FTimerHandle CooldownTimerHandle;
	FTimerHandle StaggerTimerHandle;

	TWeakObjectPtr<AActor> AttackTarget;
};