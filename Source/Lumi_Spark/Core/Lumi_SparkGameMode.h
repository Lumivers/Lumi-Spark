// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Lumi_SparkGameMode.generated.h"

class ALSPlayerController;
class ALSDefenseCore;
class ALSEnemySpawner;

UCLASS(minimalapi)
class ALumi_SparkGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALumi_SparkGameMode();
	
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandlePlayerExtraction(ALSPlayerController* PC, const struct FLSRaidReport& Report);
	
	// 权威评估全局战局结局：明确区分“撤离胜利”与“全队团灭”（仅当无人撤离且在场全员倒地/死亡时才判定团灭）
	UFUNCTION(BlueprintCallable, Category = "GameMode|Raid")
	void CheckRaidWipeCondition();

	// 塔防模式防守核心被摧毁时触发防线失守结算
	UFUNCTION(BlueprintCallable, Category = "GameMode|TowerDefense")
	void NotifyDefenseCoreDestroyed(ALSDefenseCore* DestroyedCore);

	// 塔防模式任意刷怪点全波次清场回调（全部刷怪点清空且核心存活时自动判定防线守卫胜利）
	UFUNCTION(BlueprintCallable, Category = "GameMode|TowerDefense")
	void NotifySpawnerAllWavesCleared(ALSEnemySpawner* ClearedSpawner);
	
protected:
	// 统一评估当前战局结局（可选传入正在退出的控制器以免重复统计）
	void EvaluateRaidEndCondition(AController* ExitingController = nullptr);

	// 触发全员撤离胜利结算流程
	virtual void HandleRaidExtractionVictory();

	// 触发团灭结算流程
	virtual void HandleRaidWipe();

private:
	void ExecuteDefenseVictory();

	FTimerHandle DefenseVictoryTimerHandle;
	bool bDefenseVictoryScheduled = false;
	bool bIsWorldTearingDown = false;
};