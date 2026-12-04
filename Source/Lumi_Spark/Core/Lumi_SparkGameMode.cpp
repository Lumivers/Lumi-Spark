#include "Lumi_SparkGameMode.h"
#include "Core/LSDebugHelpers.h"
#include "LSPlayerController.h"
#include "LSGameState.h"
#include "Character/LSCharacterBase.h"
#include "Core/LSEventBus.h"
#include "Extraction/LSExtractionTypes.h"
#include "Extraction/LSDefenseCore.h"
#include "Enemy/LSEnemySpawner.h"
#include "Core/LSGameInstance.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Weapon/LSGrenadeBase.h"

ALumi_SparkGameMode::ALumi_SparkGameMode()
{
	//指定默认玩家控制器
	PlayerControllerClass = ALSPlayerController::StaticClass();
	GameStateClass = ALSGameState::StaticClass();
	DefaultPawnClass = nullptr;
}

void ALumi_SparkGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	
	// 服务端更新在线玩家数并重算动态缩放
	if (ALSGameState* GS = GetGameState<ALSGameState>())
	{
		GS->SetConnectedPlayerCount(GetNumPlayers());
	}
}

void ALumi_SparkGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);

	if (bIsWorldTearingDown || (GetWorld() && GetWorld()->bIsTearingDown))
	{
		return;
	}

	if (ALSGameState* GS = GetGameState<ALSGameState>())
	{
		//减去正在退出的玩家
		GS->SetConnectedPlayerCount(FMath::Max(1, GetNumPlayers() - 1));
	}
	
	// 玩家离场后重新评估剩余人员状态，排除正在退出的控制器
	EvaluateRaidEndCondition(Exiting);
}

void ALumi_SparkGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bIsWorldTearingDown = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DefenseVictoryTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void ALumi_SparkGameMode::CheckRaidWipeCondition()
{
	EvaluateRaidEndCondition(nullptr);
}

void ALumi_SparkGameMode::NotifyDefenseCoreDestroyed(ALSDefenseCore* DestroyedCore)
{
	if (!HasAuthority() || bIsWorldTearingDown)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DefenseVictoryTimerHandle);
	}
	bDefenseVictoryScheduled = false;

	UE_LOG(LogTemp, Warning, TEXT("[GameMode] 防守核心 %s 已被摧毁，判定防线失守！"),
		DestroyedCore ? *DestroyedCore->GetName() : TEXT("Unknown"));
	HandleRaidWipe();
}

void ALumi_SparkGameMode::NotifySpawnerAllWavesCleared(ALSEnemySpawner* ClearedSpawner)
{
	if (!HasAuthority() || bIsWorldTearingDown || bDefenseVictoryScheduled)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	if (const ALSGameState* GS = GetGameState<ALSGameState>())
	{
		if (GS->IsRaidEnded())
		{
			return;
		}
	}

	// 仅在存在未摧毁的塔防核心时启用“清场即守卫胜利”，原搜打撤地图仍走撤离点流程
	bool bHasSurvivingCore = false;
	for (ALSDefenseCore* Core : TActorRange<ALSDefenseCore>(World))
	{
		if (IsValid(Core) && !Core->IsDestroyed())
		{
			bHasSurvivingCore = true;
			break;
		}
	}
	if (!bHasSurvivingCore)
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

	bDefenseVictoryScheduled = true;
	UE_LOG(LogTemp, Display, TEXT("[GameMode] 塔防全波次已肃清且核心存活，即将结算防线守卫胜利！"));
	World->GetTimerManager().SetTimer(DefenseVictoryTimerHandle, this, &ALumi_SparkGameMode::ExecuteDefenseVictory, 1.2f, false);
}

void ALumi_SparkGameMode::ExecuteDefenseVictory()
{
	bDefenseVictoryScheduled = false;
	if (!HasAuthority() || bIsWorldTearingDown)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	const ALSGameState* GS = GetGameState<ALSGameState>();
	if (!GS || GS->IsRaidEnded())
	{
		return;
	}

	bool bHasSurvivingCore = false;
	for (ALSDefenseCore* Core : TActorRange<ALSDefenseCore>(World))
	{
		if (IsValid(Core) && !Core->IsDestroyed())
		{
			bHasSurvivingCore = true;
			break;
		}
	}
	if (!bHasSurvivingCore)
	{
		return;
	}

	FLSRaidReport Report;
	Report.Status = ELSExtractionStatus::Extracted;
	Report.HazardLevel = ELSHazardDifficulty::Medium;
	if (const ULSGameInstance* GI = World->GetGameInstance<ULSGameInstance>())
	{
		if (GI->HasPendingRaidSelection())
		{
			Report.HazardLevel = GI->GetSelectedHazard();
		}
	}
	Report.RaidDurationSeconds = GS->GetElapsedRaidSeconds();
	Report.EnemiesKilled = GS->GetTotalEnemiesKilled();

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (ALSPlayerController* PC = Cast<ALSPlayerController>(It->Get()))
		{
			if (!PC->HasExtracted())
			{
				PC->EnterExtractedState(false, 0.0f);
				PC->SetHasExtracted(true);
				PC->Client_OnExtractionSuccess(Report);
			}
		}
	}

	HandleRaidExtractionVictory();
}

void ALumi_SparkGameMode::EvaluateRaidEndCondition(AController* ExitingController)
{
	if (!HasAuthority() || bIsWorldTearingDown)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World || World->bIsTearingDown)
	{
		return;
	}

	ALSGameState* GS = GetGameState<ALSGameState>();
	if (!GS || GS->IsRaidEnded())
	{
		return;
	}

	int32 ExtractedPlayers = 0;
	int32 ActiveInRaidPlayers = 0;
	int32 AliveInRaidPlayers = 0;
	int32 IncapacitatedPlayers = 0;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		ALSPlayerController* PC = Cast<ALSPlayerController>(It->Get());
		if (!PC || !IsValid(PC) || PC->IsActorBeingDestroyed() || PC == ExitingController)
		{
			continue;
		}

		// 1. 已安全撤离的玩家归入撤离胜利集合，绝对不能计入“阵亡/失能”
		if (PC->HasExtracted())
		{
			ExtractedPlayers++;
			continue;
		}

		// 2. 仍在局内的玩家，判定是否存活或已失能（死亡/倒地）
		ActiveInRaidPlayers++;
		ALSCharacterBase* ActiveChar = PC->GetPawn<ALSCharacterBase>();
		const bool bIsIncapacitated = !ActiveChar
			|| ActiveChar->IsDead()
			|| ActiveChar->IsDowned()
			|| ActiveChar->HasMatchingGameplayTag(LSTags::TAG_State_Downed)
			|| ActiveChar->ActorHasTag(TEXT("State.Downed"));

		if (bIsIncapacitated)
		{
			IncapacitatedPlayers++;
		}
		else
		{
			AliveInRaidPlayers++;
		}
	}

	// 局内所有玩家均已结束行动（没有未撤离的存活玩家）
	if (AliveInRaidPlayers == 0)
	{
		// 只要有至少一名玩家成功撤离，本局结局即为“撤离胜利”，严禁误判为团灭
		if (ExtractedPlayers > 0)
		{
			HandleRaidExtractionVictory();
		}
		// 无人撤离且场内玩家全部阵亡/倒地，才判定“全队团灭”
		else if (ActiveInRaidPlayers > 0 && IncapacitatedPlayers >= ActiveInRaidPlayers)
		{
			HandleRaidWipe();
		}
	}
}

void ALumi_SparkGameMode::HandleRaidExtractionVictory()
{
	if (!HasAuthority())
	{
		return;
	}

	if (ALSGameState* GS = GetGameState<ALSGameState>())
	{
		if (GS->IsRaidEnded())
		{
			return;
		}
		GS->SetRaidOutcome(ELSRaidOutcome::Extracted);
	}

	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnRaidEnded.Broadcast(ELSRaidOutcome::Extracted);
	}

	UE_LOG(LogTemp, Display, TEXT("[GameMode] 战局撤离胜利！已安全结束当前战局（不会误触团灭）。"));
}

void ALumi_SparkGameMode::HandleRaidWipe()
{
	if (!HasAuthority())
	{
		return;
	}

	if (ALSGameState* GS = GetGameState<ALSGameState>())
	{
		if (GS->IsRaidEnded())
		{
			return;
		}
		GS->SetRaidOutcome(ELSRaidOutcome::Wiped);
	}

	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnRaidWiped.Broadcast();
		EventBus->OnRaidEnded.Broadcast(ELSRaidOutcome::Wiped);
	}

	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (ALSPlayerController* PC = Cast<ALSPlayerController>(It->Get()))
			{
				if (!PC->HasExtracted())
				{
					PC->Client_OnRaidWiped();
				}
			}
		}
	}
	
	LS_SCREEN_DEBUG(-1, 5.0f, FColor::Red, TEXT("⚠️ 团灭！"));
}

void ALumi_SparkGameMode::HandlePlayerExtraction(ALSPlayerController* PC, const FLSRaidReport& Report)
{
	if (!HasAuthority() || !PC)
	{
		return;
	}

	PC->SetHasExtracted(true);

	UE_LOG(LogTemp, Display, TEXT("[GameMode] 玩家 %s 撤离成功！带出物品价值: %.0f"),
		*PC->GetName(), Report.TotalExtractedValue);

	// 重新评估全队战局结局（将已撤离玩家计为胜利而非团灭）
	EvaluateRaidEndCondition(nullptr);
}