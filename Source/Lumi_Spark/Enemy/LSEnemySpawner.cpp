#include "Enemy/LSEnemySpawner.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BillboardComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Enemy/LSEnemyBase.h"
#include "Enemy/LSAIController.h"
#include "Character/LSCharacterBase.h"
#include "Core/LSEventBus.h"
#include "Core/Lumi_SparkGameMode.h"
#include "Core/LSDebugHelpers.h"
#include "EngineUtils.h"
#include "Extraction/LSDefenseCore.h"

ALSEnemySpawner::ALSEnemySpawner()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

#if WITH_EDITORONLY_DATA
	EditorBillboard = CreateDefaultSubobject<UBillboardComponent>(TEXT("EditorBillboard"));
	EditorBillboard->SetupAttachment(RootComponent);
	EditorBillboard->SetRelativeLocation(FVector(0.0f, 0.0f, 60.0f));
	EditorBillboard->bIsEditorOnly = true;
#endif

	// 刷怪分布范围指示圈（纯编辑器可视化，无物理碰撞）
	SpawnAreaSphere = CreateDefaultSubobject<USphereComponent>(TEXT("SpawnAreaSphere"));
	SpawnAreaSphere->SetupAttachment(RootComponent);
	SpawnAreaSphere->SetSphereRadius(SpawnRadius);
	SpawnAreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SpawnAreaSphere->ShapeColor = FColor(80, 255, 120);
	SpawnAreaSphere->bDrawOnlyIfSelected = false;

	// 玩家进入激活范围检测圈
	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->SetupAttachment(RootComponent);
	TriggerSphere->SetSphereRadius(TriggerRadius);
	TriggerSphere->SetCollisionProfileName(TEXT("Trigger"));
	TriggerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	TriggerSphere->SetGenerateOverlapEvents(true);
	TriggerSphere->ShapeColor = FColor(255, 200, 60);

	// 可选地面标记盘（测试期间便于定位，可在蓝图替换成刷怪笼底座模型或关闭运行期显示）
	GroundMarkerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GroundMarkerMesh"));
	GroundMarkerMesh->SetupAttachment(RootComponent);
	GroundMarkerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DiscMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (DiscMeshFinder.Succeeded())
	{
		GroundMarkerMesh->SetStaticMesh(DiscMeshFinder.Object);
		GroundMarkerMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 1.5f));
		GroundMarkerMesh->SetRelativeScale3D(FVector(1.6f, 1.6f, 0.03f));
	}

	StatusLabelText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StatusLabelText"));
	StatusLabelText->SetupAttachment(RootComponent);
	StatusLabelText->SetRelativeLocation(FVector(0.0f, 0.0f, 110.0f));
	StatusLabelText->SetHorizontalAlignment(EHTA_Center);
	StatusLabelText->SetVerticalAlignment(EVRTA_TextCenter);
	StatusLabelText->SetWorldSize(28.0f);
	StatusLabelText->SetTextRenderColor(FColor(255, 110, 90));
	StatusLabelText->SetText(FText::FromString(TEXT("ENEMY SPAWNER")));

	static ConstructorHelpers::FClassFinder<ALSEnemyBase> DefaultEnemyFinder(TEXT("/Game/Enemes/BP_Enemy"));
	if (DefaultEnemyFinder.Succeeded())
	{
		DefaultEnemyClass = DefaultEnemyFinder.Class;
	}
}

void ALSEnemySpawner::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (SpawnAreaSphere)
	{
		SpawnAreaSphere->SetSphereRadius(FMath::Max(10.0f, SpawnRadius));
	}
	if (TriggerSphere)
	{
		TriggerSphere->SetSphereRadius(FMath::Max(100.0f, TriggerRadius));
		TriggerSphere->SetVisibility(TriggerMode == ELSSpawnTriggerMode::OnPlayerEnter);
	}
	UpdateVisualMarkers();
}

void ALSEnemySpawner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALSEnemySpawner, bIsActive);
	DOREPLIFETIME(ALSEnemySpawner, bIsCleared);
	DOREPLIFETIME(ALSEnemySpawner, CurrentWave);
	DOREPLIFETIME(ALSEnemySpawner, CurrentAliveCount);
}

void ALSEnemySpawner::BeginPlay()
{
	Super::BeginPlay();

	UpdateVisualMarkers();

	if (!HasAuthority())
	{
		return;
	}

	// 第一个训练场地图（ThirdPersonMap）关闭自动刷怪，避免录屏展示 3C 时被波次怪物追着打
	const FString CurrentLevelName = UGameplayStatics::GetCurrentLevelName(this, true);
	if (bDisableAutoSpawnInTrainingMap && CurrentLevelName.Equals(TEXT("ThirdPersonMap"), ESearchCase::IgnoreCase))
	{
		if (TriggerSphere)
		{
			TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		if (StatusLabelText)
		{
			StatusLabelText->SetVisibility(false);
		}
		if (GroundMarkerMesh)
		{
			GroundMarkerMesh->SetVisibility(false);
		}
		UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 在训练场地图禁用自动刷怪"), *GetName());
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s BeginPlay | TriggerMode=%d | SpawnerMode=%d | TriggerRadius=%.0f | SpawnRadius=%.0f"),
		*GetName(), static_cast<int32>(TriggerMode), static_cast<int32>(SpawnerMode), TriggerRadius, SpawnRadius);

	// 订阅全局击杀事件，确保怪物死亡当帧即结算波次计数（无需等 5 秒尸体销毁）
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnEnemyKilled.AddDynamic(this, &ALSEnemySpawner::HandleGlobalEnemyKilled);
	}

	if (TriggerSphere)
	{
		if (TriggerMode == ELSSpawnTriggerMode::OnPlayerEnter)
		{
			TriggerSphere->OnComponentBeginOverlap.AddDynamic(this, &ALSEnemySpawner::HandleTriggerBeginOverlap);

			// 开启低频轮询兜底（首检 0.1s 后执行），彻底避免开局 SpawnActor 与 Possess 时序差导致漏触发
			GetWorldTimerManager().SetTimer(TriggerPollTimerHandle, this, &ALSEnemySpawner::CheckPlayerInTriggerRadius, 0.25f, true, 0.1f);
		}
		else
		{
			TriggerSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	if (TriggerMode == ELSSpawnTriggerMode::OnBeginPlay)
	{
		ActivateSpawner();
	}
}

void ALSEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnTimerHandle);
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
		World->GetTimerManager().ClearTimer(TriggerPollTimerHandle);
	}

	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnEnemyKilled.RemoveDynamic(this, &ALSEnemySpawner::HandleGlobalEnemyKilled);
	}

	Super::EndPlay(EndPlayReason);
}

void ALSEnemySpawner::ActivateSpawner()
{
	if (!HasAuthority() || bIsCleared || bIsActive)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(TriggerPollTimerHandle);
	bIsActive = true;
	UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 已激活 (模式: %d, 触发: %d)"),
		*GetName(), static_cast<int32>(SpawnerMode), static_cast<int32>(TriggerMode));

	if (SpawnerMode == ELSSpawnerMode::ContinuousPool)
	{
		CurrentWave = 1;
		UpdateVisualMarkers();
		ScheduleNextSpawn(InitialDelay);
		LS_SCREEN_DEBUG(2020, 3.0f, FColor::Orange, FString::Printf(TEXT("⚔️ [刷怪点] %s 启动持续补兵（上限 %d 只）"), *GetName(), MaxAliveCount));
	}
	else
	{
		StartWave(1);
	}
}

void ALSEnemySpawner::DeactivateSpawner()
{
	if (!HasAuthority() || !bIsActive)
	{
		return;
	}

	bIsActive = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnTimerHandle);
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
		World->GetTimerManager().ClearTimer(TriggerPollTimerHandle);
	}
	UpdateVisualMarkers();
	UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 已暂停"), *GetName());
}

void ALSEnemySpawner::ResetSpawner()
{
	if (!HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnTimerHandle);
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
		World->GetTimerManager().ClearTimer(TriggerPollTimerHandle);
	}

	bIsActive = false;
	bIsCleared = false;
	CurrentWave = 0;
	RemainingToSpawnInWave = 0;
	ActiveEnemies.Empty();
	CurrentAliveCount = 0;
	UpdateVisualMarkers();
}

void ALSEnemySpawner::StartWave(int32 WaveNumber)
{
	if (!HasAuthority() || !bIsActive || bIsCleared)
	{
		return;
	}

	CurrentWave = WaveNumber;
	int32 PlannedCount = EnemiesPerWave;
	const int32 WaveIdx = WaveNumber - 1;
	if (WaveEnemyCounts.IsValidIndex(WaveIdx) && WaveEnemyCounts[WaveIdx] > 0)
	{
		PlannedCount = WaveEnemyCounts[WaveIdx];
	}
	RemainingToSpawnInWave = FMath::Max(1, PlannedCount);
	UpdateVisualMarkers();

	OnWaveStarted.Broadcast(CurrentWave, SpawnerMode == ELSSpawnerMode::SingleBurst ? 1 : MaxWaves);

	const FString WaveLabel = (SpawnerMode == ELSSpawnerMode::WaveBased && MaxWaves > 0)
		? FString::Printf(TEXT("第 %d / %d 波"), CurrentWave, MaxWaves)
		: FString::Printf(TEXT("第 %d 波"), CurrentWave);

	UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 开始 %s（本波数量: %d）"), *GetName(), *WaveLabel, RemainingToSpawnInWave);
	LS_SCREEN_DEBUG(2020, 3.0f, FColor::Orange,
		FString::Printf(TEXT("🚨 [%s] %s 来袭！共 %d 只敌人"), *GetName(), *WaveLabel, RemainingToSpawnInWave));

	const float Delay = (WaveNumber == 1) ? InitialDelay : 0.05f;
	ScheduleNextSpawn(Delay);
}

void ALSEnemySpawner::ScheduleNextSpawn(float Delay)
{
	UWorld* World = GetWorld();
	if (!World || !bIsActive || bIsCleared)
	{
		return;
	}

	if (Delay <= KINDA_SMALL_NUMBER)
	{
		HandleSpawnTimerTick();
	}
	else
	{
		World->GetTimerManager().SetTimer(SpawnTimerHandle, this, &ALSEnemySpawner::HandleSpawnTimerTick, Delay, false);
	}
}

void ALSEnemySpawner::HandleSpawnTimerTick()
{
	if (!HasAuthority() || !bIsActive || bIsCleared)
	{
		return;
	}

	// 清理失效弱引用，保证存活数量准确
	for (auto It = ActiveEnemies.CreateIterator(); It; ++It)
	{
		if (!It->IsValid())
		{
			It.RemoveCurrent();
		}
	}
	CurrentAliveCount = ActiveEnemies.Num();

	// 达到同时存活上限时暂缓刷怪，等有怪死亡后再继续
	if (CurrentAliveCount >= MaxAliveCount)
	{
		UpdateVisualMarkers();
		return;
	}

	if (SpawnerMode != ELSSpawnerMode::ContinuousPool && RemainingToSpawnInWave <= 0)
	{
		return;
	}

	TSubclassOf<ALSEnemyBase> ChosenClass = PickEnemyClassForCurrentWave();
	if (!ChosenClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("[刷怪点] %s 未找到可生成的敌人类！"), *GetName());
		return;
	}

	FTransform SpawnTransform;
	if (!ResolveSpawnTransform(ChosenClass, SpawnTransform))
	{
		UE_LOG(LogTemp, Warning, TEXT("[刷怪点] %s 计算生成坐标失败，稍后重试"), *GetName());
		ScheduleNextSpawn(FMath::Max(0.25f, SpawnInterval));
		return;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	if (ALSEnemyBase* SpawnedEnemy = GetWorld()->SpawnActor<ALSEnemyBase>(ChosenClass, SpawnTransform, SpawnParams))
	{
		if (!SpawnedEnemy->GetController())
		{
			SpawnedEnemy->SpawnDefaultController();
		}

		// 塔防核心优先：若关卡中存在存活的防守核心，则将默认目标设为核心（玩家射击时仍可拉走仇恨）
		if (ALSAIController* AIC = Cast<ALSAIController>(SpawnedEnemy->GetController()))
		{
			if (AActor* DefenseCoreTarget = ResolveDefenseCoreTarget())
			{
				AIC->SetDefaultObjectiveTarget(DefenseCoreTarget);
				AIC->ForceAggroTarget(DefenseCoreTarget);
			}
			else if (bAggroNearestPlayerOnSpawn)
			{
				if (AActor* NearestPlayer = FindNearestAlivePlayer(SpawnedEnemy->GetActorLocation()))
				{
					AIC->ForceAggroTarget(NearestPlayer);
				}
			}
		}

		SpawnedEnemy->OnDestroyed.AddDynamic(this, &ALSEnemySpawner::HandleSpawnedEnemyDestroyed);
		ActiveEnemies.Add(SpawnedEnemy);
		CurrentAliveCount = ActiveEnemies.Num();

		if (SpawnerMode != ELSSpawnerMode::ContinuousPool)
		{
			RemainingToSpawnInWave = FMath::Max(0, RemainingToSpawnInWave - 1);
		}

		UpdateVisualMarkers();
		OnEnemySpawned.Broadcast(SpawnedEnemy);
		Multicast_PlaySpawnFeedback(SpawnTransform.GetLocation());

		UE_LOG(LogTemp, Verbose, TEXT("[刷怪点] %s 生成敌人: %s | 存活: %d | 本波待刷: %d"),
			*GetName(), *SpawnedEnemy->GetName(), CurrentAliveCount, RemainingToSpawnInWave);
	}

	// 判断是否继续排程下一只
	const bool bNeedMoreInWave = (SpawnerMode == ELSSpawnerMode::ContinuousPool) || (RemainingToSpawnInWave > 0);
	if (bNeedMoreInWave && CurrentAliveCount < MaxAliveCount)
	{
		ScheduleNextSpawn(SpawnInterval);
	}
}

void ALSEnemySpawner::HandleWaveDelayFinished()
{
	if (!HasAuthority() || !bIsActive || bIsCleared)
	{
		return;
	}

	StartWave(CurrentWave + 1);
}

void ALSEnemySpawner::HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority() || bIsActive || bIsCleared || TriggerMode != ELSSpawnTriggerMode::OnPlayerEnter)
	{
		return;
	}

	const ALSCharacterBase* Char = Cast<ALSCharacterBase>(OtherActor);
	if (Char && Char->IsPlayerControlled() && !Char->IsDead())
	{
		UE_LOG(LogTemp, Log, TEXT("[刷怪点] 玩家 %s 进入触发区，激活 %s"), *Char->GetName(), *GetName());
		ActivateSpawner();
	}
}

void ALSEnemySpawner::CheckPlayerInTriggerRadius()
{
	if (!HasAuthority() || bIsActive || bIsCleared || TriggerMode != ELSSpawnTriggerMode::OnPlayerEnter)
	{
		GetWorldTimerManager().ClearTimer(TriggerPollTimerHandle);
		return;
	}

	if (const AActor* NearestPlayer = FindNearestAlivePlayer(GetActorLocation()))
	{
		if (FVector::DistSquared(GetActorLocation(), NearestPlayer->GetActorLocation()) <= FMath::Square(TriggerRadius))
		{
			UE_LOG(LogTemp, Log, TEXT("[刷怪点] 轮询检测到玩家 %s 处于触发范围内，激活 %s"), *NearestPlayer->GetName(), *GetName());
			ActivateSpawner();
		}
	}
}

void ALSEnemySpawner::HandleGlobalEnemyKilled(AActor* Victim, AActor* Killer)
{
	HandleTrackedEnemyRemoved(Victim);
}

void ALSEnemySpawner::HandleSpawnedEnemyDestroyed(AActor* DestroyedActor)
{
	HandleTrackedEnemyRemoved(DestroyedActor);
}

void ALSEnemySpawner::HandleTrackedEnemyRemoved(AActor* RemovedActor)
{
	if (!HasAuthority() || !RemovedActor)
	{
		return;
	}

	ALSEnemyBase* Enemy = Cast<ALSEnemyBase>(RemovedActor);
	if (!Enemy || !ActiveEnemies.Contains(Enemy))
	{
		return;
	}

	ActiveEnemies.Remove(Enemy);
	Enemy->OnDestroyed.RemoveDynamic(this, &ALSEnemySpawner::HandleSpawnedEnemyDestroyed);
	CurrentAliveCount = ActiveEnemies.Num();
	UpdateVisualMarkers();

	// 1. 持续补兵模式：有空位后立即补刷
	if (SpawnerMode == ELSSpawnerMode::ContinuousPool)
	{
		if (bIsActive && !bIsCleared && CurrentAliveCount < MaxAliveCount && !GetWorldTimerManager().IsTimerActive(SpawnTimerHandle))
		{
			ScheduleNextSpawn(SpawnInterval);
		}
		return;
	}

	// 2. 波次/单次模式：若本波还有因存活上限挂起的待刷怪，立刻恢复刷怪
	if (bIsActive && RemainingToSpawnInWave > 0)
	{
		if (CurrentAliveCount < MaxAliveCount && !GetWorldTimerManager().IsTimerActive(SpawnTimerHandle))
		{
			ScheduleNextSpawn(SpawnInterval);
		}
		return;
	}

	// 3. 本波全部刷完且全部消灭 -> 波次清空判定
	if (bIsActive && RemainingToSpawnInWave <= 0 && CurrentAliveCount == 0)
	{
		OnWaveCleared.Broadcast(CurrentWave);
		UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 第 %d 波已清空！"), *GetName(), CurrentWave);

		const bool bReachedFinalWave = (SpawnerMode == ELSSpawnerMode::SingleBurst) || (MaxWaves > 0 && CurrentWave >= MaxWaves);
		if (bReachedFinalWave)
		{
			bIsActive = false;
			bIsCleared = true;
			UpdateVisualMarkers();
			OnAllWavesCleared.Broadcast(this);

			if (UWorld* World = GetWorld())
			{
				if (ALumi_SparkGameMode* GM = World->GetAuthGameMode<ALumi_SparkGameMode>())
				{
					GM->NotifySpawnerAllWavesCleared(this);
				}
			}

			UE_LOG(LogTemp, Log, TEXT("[刷怪点] %s 全部波次已完成！"), *GetName());
			LS_SCREEN_DEBUG(2021, 4.0f, FColor::Green, FString::Printf(TEXT("✅ [%s] 区域敌人已全部肃清！"), *GetName()));

			if (bDestroyAfterAllWavesCleared)
			{
				SetLifeSpan(2.0f);
			}
		}
		else
		{
			LS_SCREEN_DEBUG(2021, 3.0f, FColor::Yellow,
				FString::Printf(TEXT("⏳ [%s] 第 %d 波已清空，%.1f 秒后下一波来袭..."), *GetName(), CurrentWave, WaveInterval));
			GetWorldTimerManager().SetTimer(WaveTimerHandle, this, &ALSEnemySpawner::HandleWaveDelayFinished, WaveInterval, false);
		}
	}
}

TSubclassOf<ALSEnemyBase> ALSEnemySpawner::PickEnemyClassForCurrentWave()
{
	TArray<const FLSEnemySpawnEntry*> EligibleEntries;
	float TotalWeight = 0.0f;

	for (const FLSEnemySpawnEntry& Entry : EnemyPool)
	{
		if (Entry.EnemyClass && CurrentWave >= Entry.MinWave && Entry.Weight > 0.0f)
		{
			EligibleEntries.Add(&Entry);
			TotalWeight += Entry.Weight;
		}
	}

	if (!EligibleEntries.IsEmpty() && TotalWeight > 0.0f)
	{
		float Roll = FMath::FRandRange(0.0f, TotalWeight);
		for (const FLSEnemySpawnEntry* Entry : EligibleEntries)
		{
			Roll -= Entry->Weight;
			if (Roll <= 0.0f)
			{
				return Entry->EnemyClass;
			}
		}
		return EligibleEntries.Last()->EnemyClass;
	}

	// 若未配置 EnemyPool，优先使用在 CDO 注册硬引用的 DefaultEnemyClass，保证打包版本能找到 BP_Enemy
	if (DefaultEnemyClass)
	{
		return DefaultEnemyClass;
	}

	if (!CachedFallbackEnemyClass)
	{
		CachedFallbackEnemyClass = LoadClass<ALSEnemyBase>(nullptr, TEXT("/Game/Enemes/BP_Enemy.BP_Enemy_C"));
		if (!CachedFallbackEnemyClass)
		{
			CachedFallbackEnemyClass = ALSEnemyBase::StaticClass();
		}
	}
	return CachedFallbackEnemyClass;
}

bool ALSEnemySpawner::ResolveSpawnTransform(TSubclassOf<ALSEnemyBase> EnemyClass, FTransform& OutTransform)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	float CapsuleHalfHeight = 90.0f;
	if (const ALSEnemyBase* EnemyCDO = EnemyClass ? EnemyClass->GetDefaultObject<ALSEnemyBase>() : nullptr)
	{
		if (const UCapsuleComponent* Capsule = EnemyCDO->GetCapsuleComponent())
		{
			CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	const FVector Origin = GetActorLocation();
	FVector GroundPoint = Origin;
	bool bFoundValidPoint = false;

	// 1. 优先尝试从 NavMesh 获取可达随机点（SpawnRadius <= 5cm 时视作固定点生成）
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		if (SpawnRadius <= 5.0f)
		{
			FNavLocation ProjectedLoc;
			if (NavSys->ProjectPointToNavigation(Origin, ProjectedLoc, FVector(120.0f, 120.0f, 300.0f)))
			{
				GroundPoint = ProjectedLoc.Location;
				bFoundValidPoint = true;
			}
		}
		else
		{
			FNavLocation RandomNavLoc;
			if (NavSys->GetRandomReachablePointInRadius(Origin, SpawnRadius, RandomNavLoc))
			{
				GroundPoint = RandomNavLoc.Location;
				bFoundValidPoint = true;
			}
		}
	}

	// 2. 若关卡尚未铺设 NavMeshBoundsVolume，自动回退至物理地面射线探测保证仍可正常刷怪
	if (!bFoundValidPoint)
	{
		if (!bLoggedMissingNavMesh)
		{
			bLoggedMissingNavMesh = true;
			UE_LOG(LogTemp, Warning, TEXT("[刷怪点] %s 未命中 NavMesh（请确认关卡已放置 NavMeshBoundsVolume），已回退使用地面射线落点"), *GetName());
		}

		const FVector2D RandOffset = (SpawnRadius > 5.0f) ? (FMath::RandPointInCircle(SpawnRadius)) : FVector2D::ZeroVector;
		const FVector ProbeStart = Origin + FVector(RandOffset.X, RandOffset.Y, 200.0f);
		const FVector ProbeEnd = ProbeStart - FVector(0.0f, 0.0f, 600.0f);

		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (World->LineTraceSingleByChannel(Hit, ProbeStart, ProbeEnd, ECC_Visibility, Params))
		{
			GroundPoint = Hit.ImpactPoint;
		}
	}

	const FVector FinalLocation = GroundPoint + FVector(0.0f, 0.0f, CapsuleHalfHeight + 4.0f);

	// 朝向最近存活玩家（仅偏航 Yaw，保持角色竖直）
	FRotator SpawnRotation = GetActorRotation();
	if (const AActor* NearestPlayer = FindNearestAlivePlayer(FinalLocation))
	{
		SpawnRotation = (NearestPlayer->GetActorLocation() - FinalLocation).Rotation();
		SpawnRotation.Pitch = 0.0f;
		SpawnRotation.Roll = 0.0f;
	}

	OutTransform = FTransform(SpawnRotation, FinalLocation);
	return true;
}

AActor* ALSEnemySpawner::ResolveDefenseCoreTarget() const
{
	if (!bPrioritizeDefenseCore)
	{
		return nullptr;
	}

	if (IsValid(PrimaryDefenseTarget))
	{
		if (const ALSDefenseCore* ExplicitCore = Cast<ALSDefenseCore>(PrimaryDefenseTarget))
		{
			if (!ExplicitCore->IsDestroyed())
			{
				return PrimaryDefenseTarget;
			}
		}
		else if (!PrimaryDefenseTarget->ActorHasTag(TEXT("State.Dead")))
		{
			return PrimaryDefenseTarget;
		}
	}

	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	for (TActorIterator<ALSDefenseCore> It(World); It; ++It)
	{
		ALSDefenseCore* Core = *It;
		if (IsValid(Core) && !Core->IsDestroyed())
		{
			return Core;
		}
	}

	return nullptr;
}

AActor* ALSEnemySpawner::FindNearestAlivePlayer(const FVector& ReferenceLocation) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	AActor* BestPlayer = nullptr;
	float BestDistSq = MAX_flt;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}

		if (const ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(Pawn))
		{
			if (LSChar->IsDead() || LSChar->IsDowned() || LSChar->IsExtracted())
			{
				continue;
			}
		}

		const float DistSq = FVector::DistSquared(ReferenceLocation, Pawn->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestPlayer = Pawn;
		}
	}

	return BestPlayer;
}

void ALSEnemySpawner::OnRep_SpawnerState()
{
	UpdateVisualMarkers();
}

void ALSEnemySpawner::UpdateVisualMarkers()
{
	if (GroundMarkerMesh)
	{
		GroundMarkerMesh->SetHiddenInGame(!bShowRuntimeMarker);
	}

	if (StatusLabelText)
	{
		StatusLabelText->SetHiddenInGame(!bShowRuntimeMarker);

		if (bIsCleared)
		{
			StatusLabelText->SetTextRenderColor(FColor(100, 255, 140));
			StatusLabelText->SetText(FText::FromString(TEXT("SPAWNER CLEARED")));
		}
		else if (bIsActive)
		{
			StatusLabelText->SetTextRenderColor(FColor(255, 130, 70));
			if (SpawnerMode == ELSSpawnerMode::ContinuousPool)
			{
				StatusLabelText->SetText(FText::FromString(FString::Printf(TEXT("ACTIVE [%d/%d]"), CurrentAliveCount, MaxAliveCount)));
			}
			else if (MaxWaves > 0)
			{
				StatusLabelText->SetText(FText::FromString(FString::Printf(TEXT("WAVE %d/%d  (ALIVE: %d)"), CurrentWave, MaxWaves, CurrentAliveCount)));
			}
			else
			{
				StatusLabelText->SetText(FText::FromString(FString::Printf(TEXT("WAVE %d  (ALIVE: %d)"), CurrentWave, CurrentAliveCount)));
			}
		}
		else
		{
			StatusLabelText->SetTextRenderColor(FColor(255, 110, 90));
			StatusLabelText->SetText(FText::FromString(TEXT("ENEMY SPAWNER")));
		}
	}
}

void ALSEnemySpawner::Multicast_PlaySpawnFeedback_Implementation(const FVector_NetQuantize& SpawnLocation)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FVector Loc(SpawnLocation);
	if (SpawnSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SpawnSound, Loc);
	}
	if (SpawnEffectNiagara)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), SpawnEffectNiagara, Loc, GetActorRotation());
	}
}
