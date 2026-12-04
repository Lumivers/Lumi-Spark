#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Core/LSTypes.h"
#include "LSAIController.generated.h"

class UAIPerceptionComponent;
class UAISenseConfig_Sight;
class UAISenseConfig_Hearing;
class UAISenseConfig_Damage;
class UBehaviorTreeComponent;
class UBlackboardComponent;
class ALSEnemyBase;

/**
 * 敌人战术 AI 控制器基类 (ALSAIController)
 */
UCLASS()
class LUMI_SPARK_API ALSAIController : public AAIController
{
	GENERATED_BODY()

public:
	ALSAIController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;

	// 感知组件全局更新回调
	UFUNCTION()
	void HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);

	// 获取当前锁定目标
	UFUNCTION(BlueprintPure, Category = "AI")
	AActor* GetTargetActor() const;

	// 强制锁定目标并进入战斗追击状态（供生成点刷怪后立即接敌）
	UFUNCTION(BlueprintCallable, Category = "AI")
	void ForceAggroTarget(AActor* Target);

	// 设置塔防模式默认进攻目标（如基地防守核心；无玩家仇恨时自动回归进攻该目标）
	UFUNCTION(BlueprintCallable, Category = "AI")
	void SetDefaultObjectiveTarget(AActor* Objective);

	// 通知 AI 控制器受控敌人刚刚受到来自指定攻击方的有效伤害（用于塔防模式下累计命中数/伤害以拉稳仇恨）
	UFUNCTION(BlueprintCallable, Category = "AI|TowerDefense")
	void NotifyDamagedByAttacker(AActor* Attacker, float DamageAmount);

protected:
	// 动态决议最高仇恨目标并写入黑板
	void UpdateBestTarget();

	// 统一应用锁定目标、黑板写入与战斗追击状态
	void ApplyCombatTarget(AActor* Target);

	// 周期性检查追击路径与高低差平台边缘脱困（无行为树兜底模式使用）
	void HandleChaseMonitorTick();

	// 当位于高台且导航网格与目标断开时，尝试朝目标方向跃下台面
	bool TryLedgeDropTowardTarget(AActor* Target);

	// 5秒脱失记忆计时到期处理
	void HandleLoseSightExpired();

	// 校验目标是否为合法可追击/可攻击的敌对存活角色
	bool IsValidCombatTarget(const AActor* Candidate) const;

	// 基于受控敌人首选攻击距离计算寻路停止半径
	float ComputeMoveAcceptanceRadius() const;

protected:
	// ─── 感知配置组件 ───
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "AI|Perception")
	TObjectPtr<UAIPerceptionComponent> AIPerceptionComp;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Sight> SightConfig;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Hearing> HearingConfig;

	UPROPERTY()
	TObjectPtr<UAISenseConfig_Damage> DamageConfig;

	// ─── 感知数值参数 ───
	UPROPERTY(EditDefaultsOnly, Category = "AI|Perception")
	float SightRadius = 2000.0f;           // 20米视距

	UPROPERTY(EditDefaultsOnly, Category = "AI|Perception")
	float LoseSightRadius = 2500.0f;       // 25米脱离视距

	UPROPERTY(EditDefaultsOnly, Category = "AI|Perception")
	float SightAngle = 90.0f;              // 90度视场半角

	UPROPERTY(EditDefaultsOnly, Category = "AI|Perception")
	float HearingRange = 3000.0f;          // 30米枪声感知

	UPROPERTY(EditDefaultsOnly, Category = "AI|Perception")
	float LoseSightDuration = 5.0f;        // 丢失视野后持续追踪记忆5秒

	// ─── 塔防模式仇恨转移与脱战回归配置 ───
	// 塔防模式下玩家连续命中多少次后可将怪物仇恨从核心身上拉走（约 2~3 枪）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "AI|TowerDefense", meta = (ClampMin = "1"))
	int32 HitsToAggroFromCore = 3;

	// 塔防模式下玩家累计造成多少伤害后也可立即拉走仇恨（兼顾榴弹/重击单发拉怪）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "AI|TowerDefense", meta = (ClampMin = "1.0"))
	float DamageToAggroFromCore = 95.0f;

	// 塔防模式下玩家拉走仇恨后的最大追击距离（厘米）；玩家拉远超过该距离后怪物放弃追击并回打核心
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "AI|TowerDefense", meta = (ClampMin = "200.0"))
	float MaxPlayerAggroDistance = 1100.0f;

	// 玩家离开 MaxPlayerAggroDistance 后的宽限秒数，超时立即清理仇恨并回归核心
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "AI|TowerDefense", meta = (ClampMin = "0.0"))
	float PlayerDisengageDelay = 0.8f;

	// 原生追击与近战出招监控定时器周期（秒）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "AI|Combat", meta = (ClampMin = "0.05"))
	float ChaseMonitorInterval = 0.15f;

private:
	FTimerHandle LoseSightTimerHandle;
	FTimerHandle ChaseMonitorTimerHandle;

	// 最近一次触发高台跃下的世界时间（防止短时间重复起跳）
	double LastLedgeDropTime = -10.0;

	// 弱引用被控制的敌人 Pawn
	TWeakObjectPtr<ALSEnemyBase> ControlledEnemy;

	// 弱引用当前原生追击目标（兜底移动模式使用）
	TWeakObjectPtr<AActor> CurrentChaseTarget;

	// 塔防模式默认进攻目标（例如 ALSDefenseCore；无玩家拉走仇恨时优先推进拆家）
	TWeakObjectPtr<AActor> DefaultObjectiveTarget;

	// 塔防模式下已触发有效拉仇恨的玩家集合（满足命中次数或累计伤害阈值后加入）
	TSet<TWeakObjectPtr<AActor>> QualifiedPlayerAggroTargets;

	// 塔防模式下对守护核心的累计分散注意力计数 (攻击者 -> <命中次数, 累计伤害>)
	TMap<TWeakObjectPtr<AActor>, TPair<int32, float>> CoreDistractProgress;

	// 追击玩家超出 MaxPlayerAggroDistance 后的累计计时（秒）
	float OutOfRangeTimer = 0.0f;

	// 检查当前是否处于“塔防优先进攻核心”状态
	bool HasActiveObjectiveTarget() const;

	// 清空玩家拉仇恨状态并立即回转进攻默认塔防目标
	void ReturnToObjectiveTarget();
};