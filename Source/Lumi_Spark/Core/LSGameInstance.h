#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "Extraction/LSExtractionTypes.h"
#include "LSGameInstance.generated.h"

/**
 * 战区关卡目录条目 (FLSRaidMapInfo)
 * 通过蓝图/C++ 配置可出击战区与未开放预告区域，避免选关界面硬编码地图路径
 */
USTRUCT(BlueprintType)
struct LUMI_SPARK_API FLSRaidMapInfo
{
	GENERATED_BODY()

	/** 战区唯一标识 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FName MapId = NAME_None;

	/** 战区展示名称 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FText DisplayName;

	/** 战区英文代号/编号 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FText RegionCode;

	/** 战区任务简报与战术说明 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FText Description;

	/** 对应关卡资源路径（如 /Game/ThirdPerson/Maps/ThirdPersonMap） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FName LevelPath = NAME_None;

	/** 默认推荐威胁等级 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	ELSHazardDifficulty DefaultHazard = ELSHazardDifficulty::Medium;

	/** 战区主题强调色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	FLinearColor ThemeColor = FLinearColor(0.28f, 0.85f, 0.96f, 1.0f);

	/** 是否已开放可出击 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RaidMap")
	bool bIsUnlocked = true;
};

/**
 * 项目全局游戏实例 (ULSGameInstance)
 * 跨关卡持久保存玩家选中的出击战区与威胁等级，并提供统一的“启动出击 / 返回主界面”切换入口
 */
UCLASS(Blueprintable)
class LUMI_SPARK_API ULSGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	ULSGameInstance();

	virtual void Init() override;
	virtual void Shutdown() override;

	/** 主菜单入口地图路径 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Menu|Config")
	FName MainMenuLevelName = TEXT("/Game/Maps/MainMenuMap");

	/** 可选战区列表（可在派生类或数据中自由增减新关卡） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Menu|Config")
	TArray<FLSRaidMapInfo> AvailableMaps;

	/** 获取当前可选战区列表 */
	UFUNCTION(BlueprintPure, Category = "Menu|Selection")
	const TArray<FLSRaidMapInfo>& GetAvailableMaps() const { return AvailableMaps; }

	/** 当前选中的战区索引 */
	UFUNCTION(BlueprintPure, Category = "Menu|Selection")
	int32 GetSelectedMapIndex() const { return SelectedMapIndex; }

	/** 当前选中的战区完整信息 */
	UFUNCTION(BlueprintPure, Category = "Menu|Selection")
	bool GetSelectedMapInfo(FLSRaidMapInfo& OutMapInfo) const;

	/** 选中指定战区（仅允许选中已解锁且索引合法的战区） */
	UFUNCTION(BlueprintCallable, Category = "Menu|Selection")
	bool SelectMapByIndex(int32 NewIndex);

	/** 设置出击威胁等级 */
	UFUNCTION(BlueprintCallable, Category = "Menu|Selection")
	void SelectHazardDifficulty(ELSHazardDifficulty NewHazard);

	/** 获取当前出击威胁等级 */
	UFUNCTION(BlueprintPure, Category = "Menu|Selection")
	ELSHazardDifficulty GetSelectedHazard() const { return SelectedHazard; }

	/** 本次战局是否经由主菜单出击配置启动 */
	UFUNCTION(BlueprintPure, Category = "Menu|Selection")
	bool HasPendingRaidSelection() const { return bHasPendingRaidSelection; }

	/** 启动当前选中的战区关卡 */
	UFUNCTION(BlueprintCallable, Category = "Menu|Navigation", meta = (WorldContext = "WorldContextObject"))
	bool LaunchSelectedRaid(const UObject* WorldContextObject);

	/** 是否在点击开始关卡后显示预加载进度条并启用异步包预热 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Menu|Loading")
	bool bEnableAsyncLevelPreload = true;

	/** 当前是否正在执行异步预加载流程 */
	UFUNCTION(BlueprintPure, Category = "Menu|Loading")
	bool IsPreloadingLevel() const { return bIsPreloadingLevel; }

	/** 当前预加载进度（0.0 ~ 1.0） */
	UFUNCTION(BlueprintPure, Category = "Menu|Loading")
	float GetPreloadProgress() const { return PreloadProgress; }

	/** 当前预加载阶段提示文案 */
	UFUNCTION(BlueprintPure, Category = "Menu|Loading")
	FText GetPreloadStatusText() const { return PreloadStatusText; }

	/** 当前正在预加载的地图显示名称 */
	UFUNCTION(BlueprintPure, Category = "Menu|Loading")
	FText GetPendingPreloadMapName() const { return PendingPreloadMapDisplayName; }

	/** 从战局返回主菜单入口（会清理暂停态） */
	UFUNCTION(BlueprintCallable, Category = "Menu|Navigation", meta = (WorldContext = "WorldContextObject"))
	void OpenMainMenuLevel(const UObject* WorldContextObject);

	/** 威胁等级中文显示名 */
	UFUNCTION(BlueprintPure, Category = "Menu|Display")
	static FText GetHazardDisplayName(ELSHazardDifficulty Hazard);

	/** 威胁等级说明文本 */
	UFUNCTION(BlueprintPure, Category = "Menu|Display")
	static FText GetHazardBrief(ELSHazardDifficulty Hazard);

protected:
	/** 初始化默认战区列表（保证无蓝图派生时开箱即用） */
	void EnsureDefaultMapCatalog();

	void StartAsyncLevelPreload(const FLSRaidMapInfo& MapInfo);
	void HandlePreloadAssetFinished(const FName& PackageName, UPackage* LoadedPackage, EAsyncLoadingResult::Type Result);
	void HandlePreloadProgressTick();
	void FinishPreloadAndOpenLevel();

	void HandlePreLoadMap(const FString& MapName);
	void HandlePostLoadMap(UWorld* LoadedWorld);

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Menu|State")
	int32 SelectedMapIndex = 0;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Menu|State")
	ELSHazardDifficulty SelectedHazard = ELSHazardDifficulty::Medium;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Menu|State")
	bool bHasPendingRaidSelection = false;

	bool bIsPreloadingLevel = false;
	float PreloadProgress = 0.0f;
	FText PreloadStatusText;
	FText PendingPreloadMapDisplayName;
	FName PendingPreloadLevelPath = NAME_None;
	TArray<FName> PreloadPackageNames;
	int32 TotalPreloadPackages = 0;
	int32 CompletedPreloadPackages = 0;
	double PreloadStartTimeSeconds = 0.0;
	FTimerHandle PreloadPollTimerHandle;

	FDelegateHandle PreLoadMapDelegateHandle;
	FDelegateHandle PostLoadMapDelegateHandle;
	TSharedPtr<struct FLSLoadingScreenSharedState, ESPMode::ThreadSafe> ActiveLoadingScreenState;
};
