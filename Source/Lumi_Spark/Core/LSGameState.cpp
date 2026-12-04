#include "Core/LSGameState.h"
#include "Core/LSEventBus.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

ALSGameState::ALSGameState()
{
	bReplicates = true;
}

void ALSGameState::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		if (const UWorld* World = GetWorld())
		{
			RaidStartWorldTime = static_cast<float>(World->GetTimeSeconds());
		}
		if (ULSEventBus* EventBus = ULSEventBus::Get(this))
		{
			EventBus->OnEnemyKilled.AddDynamic(this, &ALSGameState::HandleEnemyKilled);
		}
	}
}

void ALSGameState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnEnemyKilled.RemoveDynamic(this, &ALSGameState::HandleEnemyKilled);
	}
	Super::EndPlay(EndPlayReason);
}

void ALSGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALSGameState, ConnectedPlayerCount);
	DOREPLIFETIME(ALSGameState, bIsRaidWiped);
	DOREPLIFETIME(ALSGameState, RaidOutcome);
	DOREPLIFETIME(ALSGameState, TotalEnemiesKilled);
	DOREPLIFETIME(ALSGameState, RaidStartWorldTime);
}

float ALSGameState::GetElapsedRaidSeconds() const
{
	if (const UWorld* World = GetWorld())
	{
		return FMath::Max(0.0f, static_cast<float>(World->GetTimeSeconds()) - RaidStartWorldTime);
	}
	return 0.0f;
}

void ALSGameState::HandleEnemyKilled(AActor* Victim, AActor* Killer)
{
	if (HasAuthority() && Victim)
	{
		TotalEnemiesKilled++;
	}
}

float ALSGameState::GetDynamicHealthMultiplier() const
{
	const int32 Index = FMath::Clamp(ConnectedPlayerCount - 1, 0, HealthScaleTable.Num() - 1);
	return HealthScaleTable.IsValidIndex(Index) ? HealthScaleTable[Index] : 1.0f;
}

float ALSGameState::GetDynamicShieldMultiplier() const
{
	const int32 Index = FMath::Clamp(ConnectedPlayerCount - 1, 0, ShieldScaleTable.Num() - 1);
	return ShieldScaleTable.IsValidIndex(Index) ? ShieldScaleTable[Index] : 1.0f;
}

float ALSGameState::GetCurrentHealthMultiplier(const UObject* WorldContextObject)
{
	if (!WorldContextObject) return 1.0f;
	if (const UWorld* World = WorldContextObject->GetWorld())
	{
		if (const ALSGameState* GS = World->GetGameState<ALSGameState>())
		{
			return GS->GetDynamicHealthMultiplier();
		}
	}
	return 1.0f;
}

void ALSGameState::SetConnectedPlayerCount(int32 NewCount)
{
	if (HasAuthority())
	{
		ConnectedPlayerCount = FMath::Max(1, NewCount);
		OnPlayerCountChanged.Broadcast(ConnectedPlayerCount);
	}
}

void ALSGameState::SetRaidWiped(bool bWiped)
{
	if (HasAuthority())
	{
		SetRaidOutcome(bWiped ? ELSRaidOutcome::Wiped : ELSRaidOutcome::InProgress);
	}
}

void ALSGameState::SetRaidOutcome(ELSRaidOutcome NewOutcome)
{
	if (!HasAuthority())
	{
		return;
	}

	const bool bNewWiped = (NewOutcome == ELSRaidOutcome::Wiped);
	const bool bOutcomeChanged = (RaidOutcome != NewOutcome);
	const bool bWipeChanged = (bIsRaidWiped != bNewWiped);

	RaidOutcome = NewOutcome;
	bIsRaidWiped = bNewWiped;

	if (bWipeChanged)
	{
		OnRaidWipeStateChanged.Broadcast(bIsRaidWiped);
	}
	if (bOutcomeChanged)
	{
		OnRaidOutcomeChanged.Broadcast(RaidOutcome);
	}
}

void ALSGameState::OnRep_ConnectedPlayerCount()
{
	OnPlayerCountChanged.Broadcast(ConnectedPlayerCount);
}

void ALSGameState::OnRep_IsRaidWiped()
{
	OnRaidWipeStateChanged.Broadcast(bIsRaidWiped);
}

void ALSGameState::OnRep_RaidOutcome()
{
	OnRaidOutcomeChanged.Broadcast(RaidOutcome);
}