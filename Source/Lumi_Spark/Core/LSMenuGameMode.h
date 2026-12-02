#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "LSMenuGameMode.generated.h"

class UUserWidget;

/**
 * 主菜单专用玩家控制器 (ALSMenuPlayerController)
 * 在启动标题页/选关页期间接管本地玩家视口，屏蔽战斗输入并自动展示程序化主菜单
 */
UCLASS()
class LUMI_SPARK_API ALSMenuPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ALSMenuPlayerController();

	/** 主菜单 Widget 类（默认使用纯 C++ ULSMainMenuWidget，也支持替换为蓝图派生类） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Menu|UI")
	TSubclassOf<UUserWidget> MainMenuWidgetClass;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> MainMenuWidgetInstance = nullptr;
};

/**
 * 主菜单关卡模式 (ALSMenuGameMode)
 * 挂接于入口地图 MainMenuMap，不生成战区角色 Pawn，保证菜单阶段零战斗/AI 开销
 */
UCLASS()
class LUMI_SPARK_API ALSMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ALSMenuGameMode();
};
