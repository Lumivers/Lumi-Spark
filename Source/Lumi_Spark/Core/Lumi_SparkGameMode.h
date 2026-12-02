// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Lumi_SparkGameMode.generated.h"

class ALSPlayerController;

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
	
protected:
	// 统一评估当前战局结局（可选传入正在退出的控制器以免重复统计）
	void EvaluateRaidEndCondition(AController* ExitingController = nullptr);

	// 触发全员撤离胜利结算流程
	virtual void HandleRaidExtractionVictory();

	// 触发团灭结算流程
	virtual void HandleRaidWipe();

private:
	bool bIsWorldTearingDown = false;
};