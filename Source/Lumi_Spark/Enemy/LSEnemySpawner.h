#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/NetSerialization.h"
#include "LSEnemySpawner.generated.h"

class ALSEnemyBase;
class USphereComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class UBillboardComponent;
class UNiagaraSystem;
class USoundBase;

UENUM(BlueprintType)
enum class ELSSpawnTriggerMode : uint8
{
	OnBeginPlay		UMETA(DisplayName = "开局自动激活"),
	OnPlayerEnter	UMETA(DisplayName = "玩家进入范围触发"),
	Manual			UMETA(DisplayName = "手动/外部蓝图调用激活")
};

UENUM(BlueprintType)
enum class ELSSpawnerMode : uint8
{
	WaveBased		UMETA(DisplayName = "波次推进（清完一波进下一波）"),
	ContinuousPool	UMETA(DisplayName = "持续补兵池（维持同时存活上限）"),
	SingleBurst		UMETA(DisplayName = "单次刷怪（刷完该批即结束）")
};

/** 刷怪池单项权重配置 */
USTRUCT(BlueprintType)
struct LUMI_SPARK_API FLSEnemySpawnEntry
{
	GENERATED_BODY()

	/** 要生成的敌人类（如 BP_Enemy / LSEnemy_Elite） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner")
	TSubclassOf<ALSEnemyBase> EnemyClass;

	/** 随机抽取权重（越大出现概率越高） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "0.01", UIMin = "0.01"))
	float Weight = 1.0f;

	/** 解锁波次（1 表示第 1 波即可抽取，2 表示第 2 波起才加入随机池） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner", meta = (ClampMin = "1", UIMin = "1"))
	int32 MinWave = 1;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSSpawnerWaveStarted, int32, WaveIndex, int32, MaxWaves);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLSSpawnerWaveCleared, int32, WaveIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLSSpawnerAllCleared, ALSEnemySpawner*, Spawner);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLSSpawnerEnemySpawned, ALSEnemyBase*, SpawnedEnemy);

/**
 * 关卡敌人生成点 (ALSEnemySpawner)
 * 支持固定点位与 NavMesh 区域随机刷怪、波次/持续池/单次爆发、玩家触发与全清完成事件广播
 */
UCLASS()
class LUMI_SPARK_API ALSEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	ALSEnemySpawner();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ─── 外部控制与查询接口 ───
	/** 激活生成点开始刷怪（仅服务端有效） */
	UFUNCTION(BlueprintCallable, Category = "Spawner")
	void ActivateSpawner();

	/** 暂停/关闭生成点定时器（不影响已存活敌人） */
	UFUNCTION(BlueprintCallable, Category = "Spawner")
	void DeactivateSpawner();

	/** 重置生成点至初始未触发状态 */
	UFUNCTION(BlueprintCallable, Category = "Spawner")
	void ResetSpawner();

	UFUNCTION(BlueprintPure, Category = "Spawner")
	bool IsSpawnerActive() const { return bIsActive; }

	UFUNCTION(BlueprintPure, Category = "Spawner")
	bool IsSpawnerCleared() const { return bIsCleared; }

	UFUNCTION(BlueprintPure, Category = "Spawner")
	int32 GetCurrentWave() const { return CurrentWave; }

	UFUNCTION(BlueprintPure, Category = "Spawner")
	int32 GetMaxWaves() const { return MaxWaves; }

	UFUNCTION(BlueprintPure, Category = "Spawner")
	ELSSpawnerMode GetSpawnerMode() const { return SpawnerMode; }

	UFUNCTION(BlueprintPure, Category = "Spawner")
	int32 GetCurrentAliveCount() const { return CurrentAliveCount; }

	// ─── 关卡联动委托（可绑定至撤离点开启或局内胜利结算） ───
	UPROPERTY(BlueprintAssignable, Category = "Spawner|Events")
	FOnLSSpawnerWaveStarted OnWaveStarted;

	UPROPERTY(BlueprintAssignable, Category = "Spawner|Events")
	FOnLSSpawnerWaveCleared OnWaveCleared;

	UPROPERTY(BlueprintAssignable, Category = "Spawner|Events")
	FOnLSSpawnerAllCleared OnAllWavesCleared;

	UPROPERTY(BlueprintAssignable, Category = "Spawner|Events")
	FOnLSSpawnerEnemySpawned OnEnemySpawned;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ─── 组件 ───
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<USceneComponent> SceneRoot;

#if WITH_EDITORONLY_DATA
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<UBillboardComponent> EditorBillboard;
#endif

	/** 刷怪范围指示球（无碰撞，仅用于编辑器直观查看 SpawnRadius） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<USphereComponent> SpawnAreaSphere;

	/** 玩家靠近触发区（当 TriggerMode = OnPlayerEnter 时检测玩家重叠） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<USphereComponent> TriggerSphere;

	/** 可选地面刷怪盘/刷怪笼底座标记（测试期可设为可见，正式场景可隐藏或替换模型） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<UStaticMeshComponent> GroundMarkerMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Spawner|Components")
	TObjectPtr<UTextRenderComponent> StatusLabelText;

	// ─── 策划配置参数 ───
	/** 是否在第一个前哨训练场地图（ThirdPersonMap）中禁用自动刷怪，改为按调试按键手动召唤测试 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	bool bDisableAutoSpawnInTrainingMap = true;

	/** 激活方式 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	ELSSpawnTriggerMode TriggerMode = ELSSpawnTriggerMode::OnPlayerEnter;

	/** 刷怪逻辑模式 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	ELSSpawnerMode SpawnerMode = ELSSpawnerMode::WaveBased;

	/** 敌人权重生成池（留空时自动回退生成 DefaultEnemyClass / BP_Enemy，便于快速测试） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	TArray<FLSEnemySpawnEntry> EnemyPool;

	/** 默认回退敌人类（当 EnemyPool 为空或未配置对应波次时使用，注册于 CDO 以确保打包被正确烘焙） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	TSubclassOf<ALSEnemyBase> DefaultEnemyClass;

	/** 刷怪分布半径（厘米；设为 0 则固定在生成点中心刷怪，>0 则在半径内 NavMesh 随机落点） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float SpawnRadius = 450.0f;

	/** 玩家进入触发范围半径（厘米，仅 OnPlayerEnter 模式生效） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "100.0", UIMin = "100.0"))
	float TriggerRadius = 1600.0f;

	/** 每波刷怪总数（SingleBurst 模式下即为总刷怪数；若下方 WaveEnemyCounts 有对应波次配置则优先使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "1", UIMin = "1"))
	int32 EnemiesPerWave = 3;

	/** 可选逐波刷怪数量表（索引 0 对应第 1 波，方便策划精准调优每波增长曲线；留空时统一用 EnemiesPerWave） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	TArray<int32> WaveEnemyCounts;

	/** 最大波次数（<= 0 表示无限波次；仅 WaveBased 模式生效） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	int32 MaxWaves = 3;

	/** 允许同时存活的敌人上限（防止同屏过多导致性能下降） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "1", UIMin = "1"))
	int32 MaxAliveCount = 5;

	/** 同波内或持续池单只刷怪的时间间隔（秒，错峰生成避免单帧卡顿） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "0.05", UIMin = "0.05"))
	float SpawnInterval = 0.6f;

	/** 一波全部消灭后，进入下一波前的准备间隔（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "0.5", UIMin = "0.5"))
	float WaveInterval = 4.0f;

	/** 激活后首只怪物生成前的延迟（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float InitialDelay = 0.5f;

	/** 刷出的敌人是否立即仇恨锁定最近存活玩家（若未命中塔防核心时生效） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	bool bAggroNearestPlayerOnSpawn = true;

	/** 塔防模式：若关卡中存在防守核心（ALSDefenseCore），刷出怪物是否优先沿兵线进攻核心 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|TowerDefense")
	bool bPrioritizeDefenseCore = true;

	/** 可选显式指定本刷怪点要进攻的核心实体（留空时自动扫描关卡内首个存活的 ALSDefenseCore） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|TowerDefense", meta = (EditCondition = "bPrioritizeDefenseCore"))
	TObjectPtr<AActor> PrimaryDefenseTarget = nullptr;

	/** 是否在游戏运行时显示地面标记盘与状态文字（方便测试期定位，正式关卡可取消勾选） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Visual")
	bool bShowRuntimeMarker = true;

	/** 全部波次清完后是否自动销毁该生成点 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Spawner|Config")
	bool bDestroyAfterAllWavesCleared = false;

	/** 刷出敌人时的特效与音效（可选） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spawner|Effects")
	TObjectPtr<UNiagaraSystem> SpawnEffectNiagara;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spawner|Effects")
	TObjectPtr<USoundBase> SpawnSound;

	// ─── 网络同步状态 ───
	UPROPERTY(ReplicatedUsing = OnRep_SpawnerState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Spawner|State")
	bool bIsActive = false;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnerState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Spawner|State")
	bool bIsCleared = false;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnerState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Spawner|State")
	int32 CurrentWave = 0;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnerState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Spawner|State")
	int32 CurrentAliveCount = 0;

	UFUNCTION()
	void OnRep_SpawnerState();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlaySpawnFeedback(const FVector_NetQuantize& SpawnLocation);

	// ─── 事件回调 ───
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleGlobalEnemyKilled(AActor* Victim, AActor* Killer);

	UFUNCTION()
	void HandleSpawnedEnemyDestroyed(AActor* DestroyedActor);

private:
	void StartWave(int32 WaveNumber);
	void ScheduleNextSpawn(float Delay);
	void HandleSpawnTimerTick();
	void HandleWaveDelayFinished();
	void HandleTrackedEnemyRemoved(AActor* RemovedActor);
	void CheckPlayerInTriggerRadius();
	void UpdateVisualMarkers();

	TSubclassOf<ALSEnemyBase> PickEnemyClassForCurrentWave();
	bool ResolveSpawnTransform(TSubclassOf<ALSEnemyBase> EnemyClass, FTransform& OutTransform);
	AActor* ResolveDefenseCoreTarget() const;
	AActor* FindNearestAlivePlayer(const FVector& ReferenceLocation) const;

	TSet<TWeakObjectPtr<ALSEnemyBase>> ActiveEnemies;
	int32 RemainingToSpawnInWave = 0;
	bool bLoggedMissingNavMesh = false;

	UPROPERTY(Transient)
	TSubclassOf<ALSEnemyBase> CachedFallbackEnemyClass;

	FTimerHandle SpawnTimerHandle;
	FTimerHandle WaveTimerHandle;
	FTimerHandle TriggerPollTimerHandle;
};
