#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Extraction/LSExtractionTypes.h"
#include "ALSExtractionPoint.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class ALSPlayerController;
class USoundBase;
class USoundAttenuation;
class ALSEnemyBase;

UENUM()
enum class ELSExtractionAudioCue : uint8
{
	Start,
	CountdownTick,
	Canceled,
	Success,
	Activated,
	PenaltyReduced
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSExtractionPointStateChanged, bool, bIsActive, const FText&, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLSExtractionProgressUpdated, ALSPlayerController*, PlayerController, float, Progress, float, RemainingTime);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSExtractionPointCompleted, ALSPlayerController*, PlayerController, const FLSRaidReport&, Report);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSExtractionPenaltyUpdated, int32, AliveEnemyCount, float, PenaltySeconds);

/**
 * 局内撤离点实体 (ALSExtractionPoint)
 * 玩家进入触发区域后启动倒计时读条（默认 5 秒）
 * 离开或阵亡立即中断；倒计时结束完成权威结算并带出物资
 */
UCLASS()
class LUMI_SPARK_API ALSExtractionPoint : public AActor
{
	GENERATED_BODY()

public:
	ALSExtractionPoint();

	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ─── 撤离点基础配置 ───

	/** 撤离点名称（如：地下排污口、直升机停机坪、应急折跃舱） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	FText ExtractionPointName;

	/** 当前撤离点所属战区危险度（出击成功后扣除面罩耐久点数：简单-1 / 中等-1 / 困难-2 / 高危-3） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	ELSHazardDifficulty ZoneHazard = ELSHazardDifficulty::Medium;

	/** 成功撤离所需留在区域内的读条时长（秒，默认 15 秒战术防守） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction", meta = (ClampMin = "1.0", UIMin = "1.0"))
	float ExtractionDuration = 15.0f;

	/** 是否处于激活可用状态（支持关卡机关、拉闸通电开启） */
	UPROPERTY(ReplicatedUsing = OnRep_IsActive, EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	bool bIsActive = true;

	/** 是否在关卡内全部刷怪点清场后才自动解锁撤离点（塔防/波次防守模式使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|WaveDefense")
	bool bUnlockAfterAllSpawnersCleared = false;

	/** 是否为一次性撤离点（首个玩家/小队撤离后自动关闭通道） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction")
	bool bSingleUse = false;

	// ─── 存活敌人动态撤离时间惩罚配置 ───
	/** 是否启用“场内存活敌人数动态撤离时间惩罚”（基础时长 + 场内存活敌人数附加惩罚，清怪实时缩短） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Penalty")
	bool bEnableAliveEnemyPenalty = true;

	/** 统计存活敌人的扫描半径（厘米；<= 0 表示统计全关卡全部存活敌人，> 0 则仅统计撤离点半径内敌人） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Penalty", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "bEnableAliveEnemyPenalty"))
	float EnemyPenaltySearchRadius = 0.0f;

	/** 每名存活敌人附加的撤离时间惩罚（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Penalty", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "bEnableAliveEnemyPenalty"))
	float PenaltySecondsPerAliveEnemy = 3.0f;

	/** 存活敌人附加惩罚总时长上限（秒；<= 0 表示不设上限） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Penalty", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "bEnableAliveEnemyPenalty"))
	float MaxEnemyPenaltySeconds = 30.0f;

	/** 读条期间扫描场上新增敌人的轮询周期（秒；击杀减时通过 EventBus 瞬时响应） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Penalty", meta = (ClampMin = "0.05", UIMin = "0.05", EditCondition = "bEnableAliveEnemyPenalty"))
	float EnemyPenaltyRefreshInterval = 0.25f;

	/** 撤离读条进度同步到客户端 HUD 的间隔（秒；敌人数量变化时无视节流立即推送） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Network", meta = (ClampMin = "0.02", UIMin = "0.02"))
	float ProgressSyncInterval = 0.05f;

	// ─── 撤离成功保护与退场表现 ───
	/** 撤离成功后是否隐藏玩家模型与武器（模拟折跃/搭乘撤离载具离场） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Protection")
	bool bHidePawnOnExtraction = true;

	/** 撤离成功后延迟多少秒隐藏角色模型（0 表示立即隐藏） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Protection", meta = (ClampMin = "0.0", UIMin = "0.0", EditCondition = "bHidePawnOnExtraction"))
	float ExtractedPawnHideDelay = 0.35f;

	// ─── 撤离点音效槽位 ───
	/** 踏入撤离区开始读条提示音 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionStartSound;

	/** 读条每秒倒计时蜂鸣音（最后 3 秒自动升高音调） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionTickSound;

	/** 中途离开或倒地中断撤离提示音 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionCancelSound;

	/** 撤离成功结算音效 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionSuccessSound;

	/** 撤离点被外部机关开启时的全图/信标提示音 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionActivatedSound;

	/** 撤离期间击杀敌人缩短惩罚时间时的提示音（留空且开启下方开关时高音调复用 ExtractionTickSound） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundBase> ExtractionPenaltyReducedSound;

	/** 未单独配置减时音效时，是否复用 ExtractionTickSound（升调）作为清怪减时反馈 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	bool bFallbackTickSoundOnPenaltyReduced = true;

	/** 清怪减时提示音音调倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio", meta = (ClampMin = "0.5", ClampMax = "2.0"))
	float PenaltyReducedPitchMultiplier = 1.45f;

	/** 撤离点音效总音量倍率 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ExtractionAudioVolume = 1.0f;

	/** 3D 空间音效衰减配置（留空则自动加载项目 ATT_Default） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Extraction|Audio")
	TObjectPtr<USoundAttenuation> ExtractionSoundAttenuation;

	// ─── 外部机关控制与查询接口 ───

	/** 开启或关闭撤离点（供外部通电闸门或关卡蓝图调用） */
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void SetExtractionActive(bool bNewActive, const FText& Reason = FText::GetEmpty());

	/** 查询指定玩家当前是否正在该点读条撤离 */
	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool IsPlayerExtracting(ALSPlayerController* PC) const;

	/** 获取某玩家当前的撤离进度 (0.0 ~ 1.0) */
	UFUNCTION(BlueprintPure, Category = "Extraction")
	float GetPlayerExtractionProgress(ALSPlayerController* PC) const;

	/** 获取当前计入惩罚的存活敌人数 */
	UFUNCTION(BlueprintPure, Category = "Extraction|Penalty")
	int32 GetAliveEnemyCountForPenalty() const { return CurrentAliveEnemyCount; }

	/** 获取当前敌人惩罚附加时长（秒） */
	UFUNCTION(BlueprintPure, Category = "Extraction|Penalty")
	float GetCurrentPenaltySeconds() const { return CurrentPenaltySeconds; }

	/** 获取当前实际所需的总撤离读条时长（基础时长 + 敌人惩罚时长） */
	UFUNCTION(BlueprintPure, Category = "Extraction|Penalty")
	float GetCurrentRequiredExtractionDuration() const;

	// ─── 委托事件 ───
	UPROPERTY(BlueprintAssignable, Category = "Extraction|Events")
	FOnLSExtractionPointStateChanged OnExtractionStateChanged;

	UPROPERTY(BlueprintAssignable, Category = "Extraction|Events")
	FOnLSExtractionProgressUpdated OnExtractionProgressUpdated;

	UPROPERTY(BlueprintAssignable, Category = "Extraction|Events")
	FOnLSExtractionPointCompleted OnExtractionCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Extraction|Events")
	FOnLSExtractionPenaltyUpdated OnExtractionPenaltyUpdated;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction|Components")
	TObjectPtr<UBoxComponent> TriggerBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction|Components")
	TObjectPtr<UStaticMeshComponent> BasePlatformMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction|Components")
	TObjectPtr<UTextRenderComponent> ZoneLabelText;

	// 触发器重叠事件
	UFUNCTION()
	void HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	UFUNCTION()
	void OnRep_IsActive();

	UFUNCTION()
	void OnRep_PenaltyState();

	UFUNCTION()
	void HandleGlobalEnemyKilled(AActor* Victim, AActor* Killer);

	UFUNCTION()
	void HandleSpawnerAllWavesCleared(class ALSEnemySpawner* ClearedSpawner);

	/** 执行指定玩家的权威结算与带出 */
	void CompleteExtractionForPlayer(ALSPlayerController* PC);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayExtractionAudio(AActor* TargetPawn, ELSExtractionAudioCue Cue, float PitchMultiplier = 1.0f);

private:
	// 实时统计计入惩罚的场内存活敌人数（仅服务端权威更新，通过复制同步状态给客户端显示）
	UPROPERTY(ReplicatedUsing = OnRep_PenaltyState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Extraction|Penalty", meta = (AllowPrivateAccess = "true"))
	int32 CurrentAliveEnemyCount = 0;

	UPROPERTY(ReplicatedUsing = OnRep_PenaltyState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Extraction|Penalty", meta = (AllowPrivateAccess = "true"))
	float CurrentPenaltySeconds = 0.0f;

	// 正在该撤离点读条的玩家及其已累计停留时长（仅在服务器维护）
	TMap<TWeakObjectPtr<ALSPlayerController>, float> ExtractingPlayers;
	// 记录各玩家上次播放每秒蜂鸣的整数秒，避免 Tick 重复播音
	TMap<TWeakObjectPtr<ALSPlayerController>, int32> LastCountdownSecondMap;

	float PenaltyRefreshAccumulator = 0.0f;
	float ProgressSyncAccumulator = 0.0f;
	bool bForceProgressSyncThisTick = false;

	int32 CountLivingPenaltyEnemies(const ALSEnemyBase* ExcludeVictim = nullptr) const;
	void RefreshAliveEnemyPenalty(bool bNotifyExtractingPlayers, const ALSEnemyBase* ExcludeVictim = nullptr);
	void UpdateZoneVisualState();

	/** 辅助获取 Pawn 对应的 PlayerController */
	static ALSPlayerController* GetPlayerControllerFromActor(AActor* Actor);
};