#include "Extraction/ALSExtractionPoint.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "Core/LSPlayerController.h"
#include "Core/LSEventBus.h"
#include "Core/Lumi_SparkGameMode.h"
#include "Core/LSGameInstance.h"
#include "Core/LSGameState.h"
#include "Character/LSCharacterBase.h"
#include "Enemy/LSEnemyBase.h"
#include "Extraction/ULSCorrosionComponent.h"
#include "Extraction/ULSBackpackComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "EngineUtils.h"
#include "Enemy/LSEnemySpawner.h"

ALSExtractionPoint::ALSExtractionPoint()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // 平时不 Tick，有人踩入才启动

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	TriggerBox = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBox"));
	TriggerBox->SetupAttachment(RootComponent);
	TriggerBox->SetBoxExtent(FVector(300.0f, 300.0f, 150.0f));
	TriggerBox->SetCollisionProfileName(TEXT("Trigger"));
	TriggerBox->SetGenerateOverlapEvents(true);

	BasePlatformMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BasePlatformMesh"));
	BasePlatformMesh->SetupAttachment(RootComponent);
	BasePlatformMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultPadMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (DefaultPadMesh.Succeeded())
	{
		BasePlatformMesh->SetStaticMesh(DefaultPadMesh.Object);
		BasePlatformMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -2.0f));
		BasePlatformMesh->SetRelativeScale3D(FVector(6.0f, 6.0f, 0.06f));
	}

	ZoneLabelText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("ZoneLabelText"));
	ZoneLabelText->SetupAttachment(RootComponent);
	ZoneLabelText->SetRelativeLocation(FVector(0.0f, 0.0f, 180.0f));
	ZoneLabelText->SetHorizontalAlignment(EHTA_Center);
	ZoneLabelText->SetVerticalAlignment(EVRTA_TextCenter);
	ZoneLabelText->SetWorldSize(42.0f);
	ZoneLabelText->SetTextRenderColor(FColor(80, 255, 175));
	ZoneLabelText->SetText(FText::FromString(TEXT("EXTRACTION ZONE")));

	ExtractionPointName = FText::FromString(TEXT("紧急避难穿梭井"));

	static ConstructorHelpers::FObjectFinder<USoundAttenuation> DefaultAttenuationFinder(TEXT("/Game/Audio/AttenuationPresets/ATT_Default"));
	if (DefaultAttenuationFinder.Succeeded())
	{
		ExtractionSoundAttenuation = DefaultAttenuationFinder.Object;
	}
}

void ALSExtractionPoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALSExtractionPoint, bIsActive);
	DOREPLIFETIME(ALSExtractionPoint, CurrentAliveEnemyCount);
	DOREPLIFETIME(ALSExtractionPoint, CurrentPenaltySeconds);
}

void ALSExtractionPoint::BeginPlay()
{
	Super::BeginPlay();

	if (!ExtractionSoundAttenuation && GetNetMode() != NM_DedicatedServer)
	{
		ExtractionSoundAttenuation = LoadObject<USoundAttenuation>(nullptr, TEXT("/Game/Audio/AttenuationPresets/ATT_Default.ATT_Default"));
	}

	if (HasAuthority())
	{
		TriggerBox->OnComponentBeginOverlap.AddDynamic(this, &ALSExtractionPoint::HandleTriggerBeginOverlap);
		TriggerBox->OnComponentEndOverlap.AddDynamic(this, &ALSExtractionPoint::HandleTriggerEndOverlap);

		if (ULSEventBus* EventBus = ULSEventBus::Get(this))
		{
			EventBus->OnEnemyKilled.AddDynamic(this, &ALSExtractionPoint::HandleGlobalEnemyKilled);
		}

		RefreshAliveEnemyPenalty(false);

		if (bUnlockAfterAllSpawnersCleared)
		{
			bool bHasPendingSpawner = false;
			if (UWorld* World = GetWorld())
			{
				for (ALSEnemySpawner* Spawner : TActorRange<ALSEnemySpawner>(World))
				{
					if (!IsValid(Spawner))
					{
						continue;
					}
					Spawner->OnAllWavesCleared.AddDynamic(this, &ALSExtractionPoint::HandleSpawnerAllWavesCleared);
					if (!Spawner->IsSpawnerCleared())
					{
						bHasPendingSpawner = true;
					}
				}
			}

			if (bHasPendingSpawner)
			{
				bIsActive = false;
				OnRep_IsActive();
			}
		}
	}

	UpdateZoneVisualState();
}

void ALSExtractionPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnEnemyKilled.RemoveDynamic(this, &ALSExtractionPoint::HandleGlobalEnemyKilled);
	}
	Super::EndPlay(EndPlayReason);
}

void ALSExtractionPoint::SetExtractionActive(bool bNewActive, const FText& Reason)
{
	if (!HasAuthority()) return;

	if (bIsActive != bNewActive)
	{
		bIsActive = bNewActive;
		OnRep_IsActive();

		// 如果关闭通道，清退所有正在读条的玩家
		if (!bIsActive)
		{
			for (auto& Pair : ExtractingPlayers)
			{
				if (ALSPlayerController* PC = Pair.Key.Get())
				{
					PC->Client_OnExtractionCountdownCanceled();
					Multicast_PlayExtractionAudio(PC->GetPawn(), ELSExtractionAudioCue::Canceled, 1.0f);
				}
			}
			ExtractingPlayers.Empty();
			LastCountdownSecondMap.Empty();
			SetActorTickEnabled(false);
		}
		else
		{
			RefreshAliveEnemyPenalty(false);
			Multicast_PlayExtractionAudio(nullptr, ELSExtractionAudioCue::Activated, 1.0f);
		}

		OnExtractionStateChanged.Broadcast(bIsActive, Reason);
	}
}

bool ALSExtractionPoint::IsPlayerExtracting(ALSPlayerController* PC) const
{
	return PC && ExtractingPlayers.Contains(PC);
}

float ALSExtractionPoint::GetCurrentRequiredExtractionDuration() const
{
	return FMath::Max(1.0f, ExtractionDuration) + (bEnableAliveEnemyPenalty ? FMath::Max(0.0f, CurrentPenaltySeconds) : 0.0f);
}

float ALSExtractionPoint::GetPlayerExtractionProgress(ALSPlayerController* PC) const
{
	if (!PC) return 0.0f;
	if (const float* Elapsed = ExtractingPlayers.Find(PC))
	{
		const float Required = GetCurrentRequiredExtractionDuration();
		return FMath::Clamp(*Elapsed / FMath::Max(1.0f, Required), 0.0f, 1.0f);
	}
	return 0.0f;
}

int32 ALSExtractionPoint::CountLivingPenaltyEnemies(const ALSEnemyBase* ExcludeVictim) const
{
	UWorld* World = GetWorld();
	if (!bEnableAliveEnemyPenalty || !World)
	{
		return 0;
	}

	const bool bUseRadius = (EnemyPenaltySearchRadius > KINDA_SMALL_NUMBER);
	const float RadiusSq = bUseRadius ? FMath::Square(EnemyPenaltySearchRadius) : 0.0f;
	const FVector MyLoc = GetActorLocation();

	int32 AliveCount = 0;
	for (TActorIterator<ALSEnemyBase> It(World); It; ++It)
	{
		const ALSEnemyBase* Enemy = *It;
		if (!IsValid(Enemy) || Enemy == ExcludeVictim || Enemy->IsDead())
		{
			continue;
		}
		if (bUseRadius && FVector::DistSquared(MyLoc, Enemy->GetActorLocation()) > RadiusSq)
		{
			continue;
		}
		AliveCount++;
	}
	return AliveCount;
}

void ALSExtractionPoint::RefreshAliveEnemyPenalty(bool bNotifyExtractingPlayers, const ALSEnemyBase* ExcludeVictim)
{
	if (!HasAuthority())
	{
		return;
	}

	const int32 NewAliveCount = CountLivingPenaltyEnemies(ExcludeVictim);
	float NewPenalty = 0.0f;
	if (bEnableAliveEnemyPenalty && NewAliveCount > 0)
	{
		const float RawPenalty = static_cast<float>(NewAliveCount) * FMath::Max(0.0f, PenaltySecondsPerAliveEnemy);
		NewPenalty = (MaxEnemyPenaltySeconds > KINDA_SMALL_NUMBER) ? FMath::Min(RawPenalty, MaxEnemyPenaltySeconds) : RawPenalty;
	}

	const bool bChanged = (NewAliveCount != CurrentAliveEnemyCount) || !FMath::IsNearlyEqual(NewPenalty, CurrentPenaltySeconds);
	if (!bChanged)
	{
		return;
	}

	const float OldPenalty = CurrentPenaltySeconds;
	CurrentAliveEnemyCount = NewAliveCount;
	CurrentPenaltySeconds = NewPenalty;
	UpdateZoneVisualState();
	OnExtractionPenaltyUpdated.Broadcast(CurrentAliveEnemyCount, CurrentPenaltySeconds);

	if (bNotifyExtractingPlayers && !ExtractingPlayers.IsEmpty())
	{
		bForceProgressSyncThisTick = true;
		const float Required = GetCurrentRequiredExtractionDuration();
		const bool bPenaltyReduced = (CurrentPenaltySeconds < OldPenalty - KINDA_SMALL_NUMBER);

		for (auto& Pair : ExtractingPlayers)
		{
			ALSPlayerController* PC = Pair.Key.Get();
			if (!PC) continue;

			const float Remaining = FMath::Max(0.0f, Required - Pair.Value);
			const float Progress = FMath::Clamp(Pair.Value / FMath::Max(1.0f, Required), 0.0f, 1.0f);
			PC->Client_OnExtractionCountdownProgress(Progress, Remaining, CurrentAliveEnemyCount, CurrentPenaltySeconds);
			OnExtractionProgressUpdated.Broadcast(PC, Progress, Remaining);

			if (bPenaltyReduced)
			{
				Multicast_PlayExtractionAudio(PC->GetPawn(), ELSExtractionAudioCue::PenaltyReduced, PenaltyReducedPitchMultiplier);
			}
		}
	}
}

void ALSExtractionPoint::HandleGlobalEnemyKilled(AActor* Victim, AActor* Killer)
{
	if (!HasAuthority())
	{
		return;
	}

	const ALSEnemyBase* KilledEnemy = Cast<ALSEnemyBase>(Victim);
	RefreshAliveEnemyPenalty(!ExtractingPlayers.IsEmpty(), KilledEnemy);
}

void ALSExtractionPoint::HandleSpawnerAllWavesCleared(ALSEnemySpawner* ClearedSpawner)
{
	if (!HasAuthority() || !bUnlockAfterAllSpawnersCleared || bIsActive)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (ALSEnemySpawner* Spawner : TActorRange<ALSEnemySpawner>(World))
	{
		if (IsValid(Spawner) && !Spawner->IsSpawnerCleared())
		{
			return;
		}
	}

	SetExtractionActive(true, FText::FromString(TEXT("全部波次已肃清，撤离点已解锁！")));
}

ALSPlayerController* ALSExtractionPoint::GetPlayerControllerFromActor(AActor* Actor)
{
	if (!Actor) return nullptr;
	if (ALSCharacterBase* Char = Cast<ALSCharacterBase>(Actor))
	{
		return Cast<ALSPlayerController>(Char->GetController());
	}
	return nullptr;
}

void ALSExtractionPoint::HandleTriggerBeginOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority() || !bIsActive) return;

	ALSPlayerController* PC = GetPlayerControllerFromActor(OtherActor);
	if (!PC) return;

	ALSCharacterBase* Char = Cast<ALSCharacterBase>(OtherActor);
	if (!Char || Char->IsDead() || Char->IsDowned() || Char->IsExtracted() || PC->HasExtracted()) return;

	// 尚未在该撤离点读条
	if (!ExtractingPlayers.Contains(PC))
	{
		// 进入瞬间先刷新一次存活敌人数与动态惩罚时长
		RefreshAliveEnemyPenalty(false);
		const float RequiredDuration = GetCurrentRequiredExtractionDuration();

		ExtractingPlayers.Add(PC, 0.0f);
		LastCountdownSecondMap.Add(PC, FMath::CeilToInt(RequiredDuration));
		PenaltyRefreshAccumulator = 0.0f;
		ProgressSyncAccumulator = 0.0f;
		SetActorTickEnabled(true);

		PC->Client_OnExtractionCountdownStarted(ExtractionPointName, RequiredDuration, CurrentAliveEnemyCount, CurrentPenaltySeconds);
		OnExtractionProgressUpdated.Broadcast(PC, 0.0f, RequiredDuration);
		Multicast_PlayExtractionAudio(Char, ELSExtractionAudioCue::Start, 1.0f);
	}
}

void ALSExtractionPoint::HandleTriggerEndOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	if (!HasAuthority()) return;

	ALSPlayerController* PC = GetPlayerControllerFromActor(OtherActor);
	if (!PC) return;

	if (ExtractingPlayers.Contains(PC))
	{
		ExtractingPlayers.Remove(PC);
		LastCountdownSecondMap.Remove(PC);
		PC->Client_OnExtractionCountdownCanceled();
		OnExtractionProgressUpdated.Broadcast(PC, 0.0f, 0.0f);
		Multicast_PlayExtractionAudio(OtherActor, ELSExtractionAudioCue::Canceled, 1.0f);

		if (ExtractingPlayers.IsEmpty())
		{
			SetActorTickEnabled(false);
		}
	}
}

void ALSExtractionPoint::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!HasAuthority() || ExtractingPlayers.IsEmpty())
	{
		SetActorTickEnabled(false);
		return;
	}

	// 低频轮询兜底检测新刷出的敌人（击杀减时已由 HandleGlobalEnemyKilled 瞬时响应）
	if (bEnableAliveEnemyPenalty)
	{
		PenaltyRefreshAccumulator += DeltaTime;
		if (PenaltyRefreshAccumulator >= EnemyPenaltyRefreshInterval)
		{
			PenaltyRefreshAccumulator = 0.0f;
			RefreshAliveEnemyPenalty(true);
		}
	}

	ProgressSyncAccumulator += DeltaTime;
	const bool bShouldSyncRPC = bForceProgressSyncThisTick || (ProgressSyncAccumulator >= ProgressSyncInterval);
	if (bShouldSyncRPC)
	{
		ProgressSyncAccumulator = 0.0f;
		bForceProgressSyncThisTick = false;
	}

	const float RequiredDuration = GetCurrentRequiredExtractionDuration();
	TArray<ALSPlayerController*> ToExtract;
	TArray<ALSPlayerController*> ToCancel;

	for (auto& Pair : ExtractingPlayers)
	{
		ALSPlayerController* PC = Pair.Key.Get();
		if (!PC)
		{
			ToCancel.Add(Pair.Key.Get());
			continue;
		}

		APawn* Pawn = PC->GetPawn();
		ALSCharacterBase* Char = Cast<ALSCharacterBase>(Pawn);

		// 中途阵亡或倒地，打断撤离
		if (!Char || Char->IsDead() || Char->IsDowned() || Char->IsExtracted() || !TriggerBox->IsOverlappingActor(Char))
		{
			ToCancel.Add(PC);
			continue;
		}

		// 累加读条时长（基础时长 + 当前存活敌人动态惩罚）
		Pair.Value += DeltaTime;
		const float Remaining = FMath::Max(0.0f, RequiredDuration - Pair.Value);
		const float Progress = FMath::Clamp(Pair.Value / FMath::Max(1.0f, RequiredDuration), 0.0f, 1.0f);

		if (bShouldSyncRPC)
		{
			PC->Client_OnExtractionCountdownProgress(Progress, Remaining, CurrentAliveEnemyCount, CurrentPenaltySeconds);
		}
		OnExtractionProgressUpdated.Broadcast(PC, Progress, Remaining);

		// 每当剩余整秒减少时触发一次倒计时蜂鸣（最后 3 秒升高音调提示即将起飞）
		const int32 WholeRemainingSec = FMath::CeilToInt(Remaining);
		int32* LastSec = LastCountdownSecondMap.Find(PC);
		if (WholeRemainingSec > 0 && (!LastSec || WholeRemainingSec < *LastSec))
		{
			LastCountdownSecondMap.Add(PC, WholeRemainingSec);
			const float TickPitch = (WholeRemainingSec <= 3) ? 1.25f : 1.0f;
			Multicast_PlayExtractionAudio(Char, ELSExtractionAudioCue::CountdownTick, TickPitch);
		}

		// 倒计时结束，加入结算列表
		if (Pair.Value >= RequiredDuration)
		{
			ToExtract.Add(PC);
		}
	}

	for (ALSPlayerController* CancelPC : ToCancel)
	{
		if (CancelPC)
		{
			CancelPC->Client_OnExtractionCountdownCanceled();
			OnExtractionProgressUpdated.Broadcast(CancelPC, 0.0f, 0.0f);
			Multicast_PlayExtractionAudio(CancelPC->GetPawn(), ELSExtractionAudioCue::Canceled, 1.0f);
		}
		ExtractingPlayers.Remove(CancelPC);
		LastCountdownSecondMap.Remove(CancelPC);
	}

	for (ALSPlayerController* ExtractPC : ToExtract)
	{
		ExtractingPlayers.Remove(ExtractPC);
		LastCountdownSecondMap.Remove(ExtractPC);
		CompleteExtractionForPlayer(ExtractPC);
	}

	if (ExtractingPlayers.IsEmpty())
	{
		SetActorTickEnabled(false);
	}
}

void ALSExtractionPoint::CompleteExtractionForPlayer(ALSPlayerController* PC)
{
	if (!HasAuthority() || !PC || PC->HasExtracted()) return;

	// 1. 汇总背包与安全箱战利品
	ULSBackpackComponent* Backpack = PC->GetBackpackComponent();
	const float TotalValue = Backpack ? Backpack->CalculateTotalLootValue() : 0.0f;
	TArray<FLSInventoryItem> AllLoot;
	if (Backpack)
	{
		AllLoot.Append(Backpack->BackpackSlots);
		AllLoot.Append(Backpack->SecureBoxSlots);
	}

	// 2. 构建权威战报（同步行动耗时、消灭敌人数，若由主菜单选关进入则按玩家所选威胁评级记录）
	FLSRaidReport Report;
	Report.Status = ELSExtractionStatus::Extracted;
	Report.HazardLevel = ZoneHazard;
	if (const UWorld* World = GetWorld())
	{
		if (const ULSGameInstance* GI = World->GetGameInstance<ULSGameInstance>())
		{
			if (GI->HasPendingRaidSelection())
			{
				Report.HazardLevel = GI->GetSelectedHazard();
			}
		}
		if (const ALSGameState* GS = World->GetGameState<ALSGameState>())
		{
			Report.RaidDurationSeconds = GS->GetElapsedRaidSeconds();
			Report.EnemiesKilled = GS->GetTotalEnemiesKilled();
		}
		else
		{
			Report.RaidDurationSeconds = static_cast<float>(World->GetTimeSeconds());
		}
	}
	Report.TotalExtractedValue = TotalValue;
	Report.ExtractedItemCount = AllLoot.Num();
	Report.ExtractedLoot = AllLoot;

	// 3. 先启用无敌与退场保护并标记已撤离，确保后续 GameMode 战局评估与 AI 索敌立即生效
	PC->EnterExtractedState(bHidePawnOnExtraction, ExtractedPawnHideDelay);

	// 4. 事件广播与通知
	OnExtractionCompleted.Broadcast(PC, Report);

	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnPlayerExtracted.Broadcast(PC, Report);
	}

	if (ALumi_SparkGameMode* GM = GetWorld()->GetAuthGameMode<ALumi_SparkGameMode>())
	{
		GM->HandlePlayerExtraction(PC, Report);
	}

	PC->Client_OnExtractionSuccess(Report);
	Multicast_PlayExtractionAudio(PC->GetPawn(), ELSExtractionAudioCue::Success, 1.0f);

	// 5. 若为一次性通道，立即关闭
	if (bSingleUse)
	{
		SetExtractionActive(false, FText::FromString(TEXT("撤离点已满载关闭")));
	}
}

void ALSExtractionPoint::OnRep_IsActive()
{
	UpdateZoneVisualState();
}

void ALSExtractionPoint::OnRep_PenaltyState()
{
	UpdateZoneVisualState();
	OnExtractionPenaltyUpdated.Broadcast(CurrentAliveEnemyCount, CurrentPenaltySeconds);
}

void ALSExtractionPoint::UpdateZoneVisualState()
{
	if (!ZoneLabelText)
	{
		return;
	}

	if (!bIsActive)
	{
		ZoneLabelText->SetTextRenderColor(FColor(150, 150, 150));
		ZoneLabelText->SetText(FText::FromString(TEXT("EXTRACTION CLOSED")));
	}
	else if (bEnableAliveEnemyPenalty && CurrentAliveEnemyCount > 0 && CurrentPenaltySeconds > KINDA_SMALL_NUMBER)
	{
		ZoneLabelText->SetTextRenderColor(FColor(255, 195, 75));
		ZoneLabelText->SetText(FText::FromString(FString::Printf(
			TEXT("EXTRACTION ZONE\n(+%ds PENALTY | %d HOSTILES)"),
			FMath::RoundToInt(CurrentPenaltySeconds),
			CurrentAliveEnemyCount)));
	}
	else
	{
		ZoneLabelText->SetTextRenderColor(FColor(80, 255, 175));
		ZoneLabelText->SetText(FText::FromString(TEXT("EXTRACTION ZONE")));
	}
}

void ALSExtractionPoint::Multicast_PlayExtractionAudio_Implementation(AActor* TargetPawn, ELSExtractionAudioCue Cue, float PitchMultiplier)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	USoundBase* SoundToPlay = nullptr;
	switch (Cue)
	{
	case ELSExtractionAudioCue::Start:
		SoundToPlay = ExtractionStartSound;
		break;
	case ELSExtractionAudioCue::CountdownTick:
		SoundToPlay = ExtractionTickSound;
		break;
	case ELSExtractionAudioCue::Canceled:
		SoundToPlay = ExtractionCancelSound;
		break;
	case ELSExtractionAudioCue::Success:
		SoundToPlay = ExtractionSuccessSound;
		break;
	case ELSExtractionAudioCue::Activated:
		SoundToPlay = ExtractionActivatedSound;
		break;
	case ELSExtractionAudioCue::PenaltyReduced:
		SoundToPlay = ExtractionPenaltyReducedSound
			? ExtractionPenaltyReducedSound.Get()
			: (bFallbackTickSoundOnPenaltyReduced ? ExtractionTickSound.Get() : nullptr);
		break;
	}

	if (!SoundToPlay || ExtractionAudioVolume <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	// 撤离提示音优先让正在读条的本地玩家以 2D 清晰听见；全局激活音或队友视角以 3D 衰减播放
	if (const APawn* Pawn = Cast<APawn>(TargetPawn))
	{
		if (Pawn->IsLocallyControlled())
		{
			UGameplayStatics::PlaySound2D(this, SoundToPlay, ExtractionAudioVolume, PitchMultiplier);
			return;
		}
	}

	if (Cue == ELSExtractionAudioCue::Activated || Cue == ELSExtractionAudioCue::Success)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SoundToPlay, GetActorLocation(), ExtractionAudioVolume, PitchMultiplier, 0.0f, ExtractionSoundAttenuation);
	}
}