#include "Core/LSGameInstance.h"
#include "Core/LSGameUserSettings.h"
#include "Kismet/GameplayStatics.h"
#include "MoviePlayer.h"
#include "ShaderPipelineCache.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"
#include <atomic>

// 供主线程与 MoviePlayer Slate 加载线程安全共享的无 UObject 状态容器
struct FLSLoadingScreenSharedState
{
	FString MapTitle;
	std::atomic<bool> bMapLoaded{ false };
	std::atomic<bool> bIsMainMenu{ false };
	std::atomic<uint32> InitialPSOs{ 0 };
	std::atomic<float> VisualProgress{ 0.12f };
	double StartPlatformSeconds = 0.0;
};

namespace
{
	using FLSLoadingScreenSharedStatePtr = TSharedPtr<FLSLoadingScreenSharedState, ESPMode::ThreadSafe>;

	class SLSLoadingScreenWidget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SLSLoadingScreenWidget) {}
			SLATE_ARGUMENT(FLSLoadingScreenSharedStatePtr, SharedState)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			SharedState = InArgs._SharedState;

			const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
			FSlateFontInfo TitleFont = FCoreStyle::Get().GetFontStyle(TEXT("NormalFont"));
			TitleFont.Size = 24;
			FSlateFontInfo SubFont = FCoreStyle::Get().GetFontStyle(TEXT("NormalFont"));
			SubFont.Size = 13;

			ProgressBarStyle.SetBackgroundImage(*WhiteBrush);
			ProgressBarStyle.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.08f, 0.11f, 0.17f, 1.0f));
			ProgressBarStyle.SetFillImage(*WhiteBrush);
			ProgressBarStyle.FillImage.TintColor = FSlateColor(FLinearColor(0.14f, 0.78f, 0.68f, 1.0f));

			ChildSlot
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.055f, 1.0f))
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				[
					SNew(SBox)
					.WidthOverride(640.0f)
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(FLinearColor(0.05f, 0.07f, 0.11f, 0.96f))
						.Padding(FMargin(36.0f, 30.0f))
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 8.0f)
							[
								SNew(STextBlock)
								.Text(this, &SLSLoadingScreenWidget::GetTitleText)
								.Font(TitleFont)
								.ColorAndOpacity(FLinearColor(0.95f, 0.97f, 1.0f, 1.0f))
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							.Padding(0.0f, 0.0f, 0.0f, 18.0f)
							[
								SNew(STextBlock)
								.Text(this, &SLSLoadingScreenWidget::GetStatusText)
								.Font(SubFont)
								.ColorAndOpacity(FLinearColor(0.68f, 0.80f, 0.88f, 0.95f))
							]
							+ SVerticalBox::Slot()
							.AutoHeight()
							[
								SNew(SBox)
								.HeightOverride(12.0f)
								[
									SNew(SProgressBar)
									.Style(&ProgressBarStyle)
									.Percent(this, &SLSLoadingScreenWidget::GetProgressPercent)
								]
							]
						]
					]
				]
			];
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override
		{
			SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

			if (!SharedState.IsValid())
			{
				return;
			}

			const bool bLoaded = SharedState->bMapLoaded.load();
			const uint32 RemainingPSOs = FShaderPipelineCache::NumPrecompilesRemaining();
			if (RemainingPSOs > SharedState->InitialPSOs.load())
			{
				SharedState->InitialPSOs.store(RemainingPSOs);
			}

			float TargetProgress = 0.72f;
			if (!bLoaded)
			{
				const float Elapsed = static_cast<float>(FPlatformTime::Seconds() - SharedState->StartPlatformSeconds);
				TargetProgress = FMath::Clamp(0.12f + 0.62f * (1.0f - FMath::Exp(-Elapsed * 1.1f)), 0.12f, 0.74f);
			}
			else if (RemainingPSOs > 0)
			{
				const uint32 InitCount = FMath::Max<uint32>(1, SharedState->InitialPSOs.load());
				const float PsoRatio = 1.0f - FMath::Clamp(static_cast<float>(RemainingPSOs) / static_cast<float>(InitCount), 0.0f, 1.0f);
				TargetProgress = 0.75f + 0.22f * PsoRatio;
			}
			else
			{
				TargetProgress = 1.0f;
			}

			const float Curr = SharedState->VisualProgress.load();
			const float Next = FMath::FInterpTo(Curr, TargetProgress, FMath::Max(0.01f, InDeltaTime), bLoaded ? 7.5f : 3.5f);
			SharedState->VisualProgress.store(Next);
		}

	private:
		FText GetTitleText() const
		{
			if (SharedState.IsValid() && !SharedState->MapTitle.IsEmpty())
			{
				return FText::FromString(FString::Printf(TEXT("正在进入：%s"), *SharedState->MapTitle));
			}
			return FText::FromString(TEXT("正在加载关卡"));
		}

		FText GetStatusText() const
		{
			if (!SharedState.IsValid())
			{
				return FText::FromString(TEXT("准备中..."));
			}

			const int32 Pct = FMath::Clamp(FMath::RoundToInt(SharedState->VisualProgress.load() * 100.0f), 0, 100);
			const uint32 RemainingPSOs = FShaderPipelineCache::NumPrecompilesRemaining();

			if (!SharedState->bMapLoaded.load())
			{
				return FText::FromString(FString::Printf(TEXT("正在加载地图与场景资源... %d%%"), Pct));
			}
			if (RemainingPSOs > 0)
			{
				return FText::FromString(FString::Printf(TEXT("正在预编译着色器（剩余 %u 个）... %d%%"), RemainingPSOs, Pct));
			}
			return FText::FromString(FString::Printf(TEXT("正在预热场景与特效... %d%%"), Pct));
		}

		TOptional<float> GetProgressPercent() const
		{
			return SharedState.IsValid() ? SharedState->VisualProgress.load() : 0.0f;
		}

		TSharedPtr<FLSLoadingScreenSharedState, ESPMode::ThreadSafe> SharedState;
		FProgressBarStyle ProgressBarStyle;
	};
}

ULSGameInstance::ULSGameInstance()
{
	EnsureDefaultMapCatalog();
}

void ULSGameInstance::Init()
{
	Super::Init();

	if (!IsRunningDedicatedServer())
	{
		PreLoadMapDelegateHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &ULSGameInstance::HandlePreLoadMap);
		PostLoadMapDelegateHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ULSGameInstance::HandlePostLoadMap);

		if (ULSGameUserSettings* UserSettings = ULSGameUserSettings::GetLSGameUserSettings())
		{
			// 编辑器 PIE 下不强行覆盖视口渲染 CVar，打包/独立运行模式立即应用全部用户画质与音频设置
			UserSettings->ApplyRuntimeAudioAndCVars(!GIsEditor);
		}
	}
}

void ULSGameInstance::Shutdown()
{
	GetTimerManager().ClearTimer(PreloadPollTimerHandle);
	bIsPreloadingLevel = false;

	if (PreLoadMapDelegateHandle.IsValid())
	{
		FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapDelegateHandle);
		PreLoadMapDelegateHandle.Reset();
	}
	if (PostLoadMapDelegateHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapDelegateHandle);
		PostLoadMapDelegateHandle.Reset();
	}

	Super::Shutdown();
}

void ULSGameInstance::EnsureDefaultMapCatalog()
{
	if (!AvailableMaps.IsEmpty())
	{
		return;
	}

	// 1 号战区：当前唯一可玩实机闭环关卡
	FLSRaidMapInfo OutpostMap;
	OutpostMap.MapId = TEXT("Zone_01_Outpost");
	OutpostMap.DisplayName = FText::FromString(TEXT("前哨训练场（波次撤离）"));
	OutpostMap.RegionCode = FText::FromString(TEXT("MAP 01 · 波次撤离"));
	OutpostMap.Description = FText::FromString(TEXT(
		"基础波次防守 + 撤离地图。冰属性步枪减速、E 键聚怪手雷聚拢目标、火属性榴弹打融化清怪；\n"
		"击杀敌人可缩短撤离等待时间，清退攻势后前往撤离点完成撤离。"));
	OutpostMap.LevelPath = TEXT("/Game/ThirdPerson/Maps/ThirdPersonMap");
	OutpostMap.DefaultHazard = ELSHazardDifficulty::Medium;
	OutpostMap.ThemeColor = FLinearColor(0.24f, 0.85f, 0.94f, 1.0f);
	OutpostMap.bIsUnlocked = true;
	AvailableMaps.Add(MoveTemp(OutpostMap));

	// 2 号战区：三路汇流塔防地图
	FLSRaidMapInfo BastionMap;
	BastionMap.MapId = TEXT("Zone_02_Bastion");
	BastionMap.DisplayName = FText::FromString(TEXT("高台防线（塔防模式）"));
	BastionMap.RegionCode = FText::FromString(TEXT("MAP 02 · 核心守卫"));
	BastionMap.Description = FText::FromString(TEXT(
		"三路汇流塔防地图。敌人会从左/中/右三扇闸门分批进攻中央防守核心；\n"
		"可利用二层高台与拐角掩体架枪控场，守住全部 4 波攻势且核心存活即可获胜。"));
	BastionMap.LevelPath = TEXT("/Game/Maps/TowerDefenseMap");
	BastionMap.DefaultHazard = ELSHazardDifficulty::Hard;
	BastionMap.ThemeColor = FLinearColor(0.28f, 0.92f, 0.72f, 1.0f);
	BastionMap.bIsUnlocked = true;
	AvailableMaps.Add(MoveTemp(BastionMap));

	SelectedMapIndex = 0;
	SelectedHazard = AvailableMaps[0].DefaultHazard;
}

bool ULSGameInstance::GetSelectedMapInfo(FLSRaidMapInfo& OutMapInfo) const
{
	if (AvailableMaps.IsValidIndex(SelectedMapIndex))
	{
		OutMapInfo = AvailableMaps[SelectedMapIndex];
		return true;
	}
	return false;
}

bool ULSGameInstance::SelectMapByIndex(int32 NewIndex)
{
	if (!AvailableMaps.IsValidIndex(NewIndex))
	{
		return false;
	}

	const FLSRaidMapInfo& Candidate = AvailableMaps[NewIndex];
	if (!Candidate.bIsUnlocked || Candidate.LevelPath.IsNone())
	{
		return false;
	}

	SelectedMapIndex = NewIndex;
	return true;
}

void ULSGameInstance::SelectHazardDifficulty(ELSHazardDifficulty NewHazard)
{
	SelectedHazard = NewHazard;
}

bool ULSGameInstance::LaunchSelectedRaid(const UObject* WorldContextObject)
{
	EnsureDefaultMapCatalog();

	FLSRaidMapInfo MapInfo;
	if (!GetSelectedMapInfo(MapInfo) || !MapInfo.bIsUnlocked || MapInfo.LevelPath.IsNone())
	{
		// 若当前索引意外指向未解锁项，回退到首个已解锁战区
		bool bFoundUnlocked = false;
		for (int32 i = 0; i < AvailableMaps.Num(); ++i)
		{
			if (AvailableMaps[i].bIsUnlocked && !AvailableMaps[i].LevelPath.IsNone())
			{
				SelectedMapIndex = i;
				MapInfo = AvailableMaps[i];
				bFoundUnlocked = true;
				break;
			}
		}
		if (!bFoundUnlocked)
		{
			return false;
		}
	}

	bHasPendingRaidSelection = true;

	const UObject* Context = WorldContextObject ? WorldContextObject : this;
	UGameplayStatics::SetGamePaused(Context, false);

	if (bEnableAsyncLevelPreload)
	{
		StartAsyncLevelPreload(MapInfo);
		return true;
	}

	UGameplayStatics::OpenLevel(Context, MapInfo.LevelPath);
	return true;
}

void ULSGameInstance::StartAsyncLevelPreload(const FLSRaidMapInfo& MapInfo)
{
	if (bIsPreloadingLevel)
	{
		return;
	}

	GetTimerManager().ClearTimer(PreloadPollTimerHandle);
	PreloadPackageNames.Reset();
	CompletedPreloadPackages = 0;
	TotalPreloadPackages = 0;
	PreloadProgress = 0.05f;
	PendingPreloadLevelPath = MapInfo.LevelPath;
	PendingPreloadMapDisplayName = MapInfo.DisplayName;
	PreloadStatusText = FText::FromString(TEXT("正在预加载地图与核心战斗资源... 5%"));
	bIsPreloadingLevel = true;
	PreloadStartTimeSeconds = FPlatformTime::Seconds();

#if WITH_EDITOR
	// 编辑器模式下加载未烘焙资产时，UE 5.4 并发 LoadPackageAsync 会在 OnEndLoadPackage 阶段触发
	// AnimationData 插件 (UncookedOnly) 的 OnAnimModelLoaded -> GetObjectBinding() 空指针竞态断言。
	// 因此编辑器/PIE 中跳过并发异步预加载，保留短时加载过渡并在随后由 OpenLevel 同步切图；
	// 打包版 (!WITH_EDITOR) 无该编辑器模块且资产已烘焙，仍完整执行下列异步预加载。
	PreloadStatusText = FText::FromString(TEXT("编辑器环境准备切换关卡... 5%"));
#else
	// 需要同步提前预热的战斗高频资源，避免落地开火/丢雷瞬间卡顿
	TArray<FString> PackagePathsToPreload;
	PackagePathsToPreload.Add(MapInfo.LevelPath.ToString());
	PackagePathsToPreload.Add(TEXT("/Game/Effects/Particles/Grenades/NS_AnemoVortex"));
	PackagePathsToPreload.Add(TEXT("/Game/Effects/Particles/Grenades/M_Anemo_ReverseRipple"));
	PackagePathsToPreload.Add(TEXT("/Game/AdvancedLocomotionV4/CharacterAssets/MannequinSkeleton/Materials/M_AnimMan_Default"));
	PackagePathsToPreload.Add(TEXT("/Game/AdvancedLocomotionV4/Props/Materials/M_Prop"));
	PackagePathsToPreload.Add(TEXT("/Game/Enemes/BP_Enemy"));
	PackagePathsToPreload.Add(TEXT("/Game/Weapons/BP_Rifle"));
	PackagePathsToPreload.Add(TEXT("/Game/Weapons/BP_PyroLauncher"));

	TotalPreloadPackages = PackagePathsToPreload.Num();

	for (const FString& PkgPath : PackagePathsToPreload)
	{
		const FName PkgFName(*PkgPath);
		PreloadPackageNames.Add(PkgFName);

		FLoadPackageAsyncDelegate CompletionDelegate = FLoadPackageAsyncDelegate::CreateUObject(this, &ULSGameInstance::HandlePreloadAssetFinished);
		LoadPackageAsync(PkgPath, CompletionDelegate);
	}
#endif

	GetTimerManager().SetTimer(PreloadPollTimerHandle, this, &ULSGameInstance::HandlePreloadProgressTick, 0.03f, true);
}

void ULSGameInstance::HandlePreloadAssetFinished(const FName& PackageName, UPackage* LoadedPackage, EAsyncLoadingResult::Type Result)
{
	if (!bIsPreloadingLevel)
	{
		return;
	}

	CompletedPreloadPackages = FMath::Min(TotalPreloadPackages, CompletedPreloadPackages + 1);
}

void ULSGameInstance::HandlePreloadProgressTick()
{
	if (!bIsPreloadingLevel)
	{
		GetTimerManager().ClearTimer(PreloadPollTimerHandle);
		return;
	}

	// 计算每个预加载包的真实异步加载进度均值
	float AccumulatedRatio = 0.0f;
	for (const FName& PkgName : PreloadPackageNames)
	{
		const float Pct = GetAsyncLoadPercentage(PkgName);
		if (Pct < 0.0f)
		{
			// 已驻留内存或已完成加载
			AccumulatedRatio += 1.0f;
		}
		else
		{
			AccumulatedRatio += FMath::Clamp(Pct / 100.0f, 0.0f, 1.0f);
		}
	}

	const float RawRatio = (TotalPreloadPackages > 0)
		? FMath::Max(AccumulatedRatio / static_cast<float>(TotalPreloadPackages),
			static_cast<float>(CompletedPreloadPackages) / static_cast<float>(TotalPreloadPackages))
		: 1.0f;

	const float Elapsed = static_cast<float>(FPlatformTime::Seconds() - PreloadStartTimeSeconds);
	// 即使资源已在缓存里，也让进度条在约 0.35s 内平滑跑满避免闪烁跳变
	const float SmoothCap = FMath::Clamp(Elapsed / 0.35f, 0.08f, 1.0f);
	const float TargetProgress = FMath::Min(RawRatio, SmoothCap);
	PreloadProgress = FMath::FInterpTo(PreloadProgress, TargetProgress, 0.03f, 14.0f);

	const uint32 RemainingPSOs = FShaderPipelineCache::NumPrecompilesRemaining();
	const int32 DisplayPct = FMath::Clamp(FMath::RoundToInt(PreloadProgress * 100.0f), 0, 100);
	if (RemainingPSOs > 0)
	{
		PreloadStatusText = FText::FromString(FString::Printf(TEXT("正在预编译着色器（剩余 %u）... %d%%"), RemainingPSOs, DisplayPct));
	}
	else if (CompletedPreloadPackages < TotalPreloadPackages)
	{
		PreloadStatusText = FText::FromString(FString::Printf(TEXT("正在预加载关卡与武器资源 (%d/%d)... %d%%"),
			CompletedPreloadPackages, TotalPreloadPackages, DisplayPct));
	}
	else
	{
		PreloadStatusText = FText::FromString(FString::Printf(TEXT("资源就绪，即将进入关卡... %d%%"), DisplayPct));
	}

	if (CompletedPreloadPackages >= TotalPreloadPackages && Elapsed >= 0.35f)
	{
		FinishPreloadAndOpenLevel();
	}
}

void ULSGameInstance::FinishPreloadAndOpenLevel()
{
	GetTimerManager().ClearTimer(PreloadPollTimerHandle);
	PreloadProgress = 1.0f;
	PreloadStatusText = FText::FromString(TEXT("正在切换关卡... 100%"));
	bIsPreloadingLevel = false;

	const FName TargetLevel = PendingPreloadLevelPath;
	if (!TargetLevel.IsNone())
	{
		UGameplayStatics::OpenLevel(this, TargetLevel);
	}
}

void ULSGameInstance::HandlePreLoadMap(const FString& MapName)
{
	if (IsRunningDedicatedServer() || !IsMoviePlayerEnabled())
	{
		return;
	}

	const bool bIsMainMenu = !MainMenuLevelName.IsNone() && MapName.Contains(MainMenuLevelName.ToString());

	ActiveLoadingScreenState = MakeShared<FLSLoadingScreenSharedState, ESPMode::ThreadSafe>();
	ActiveLoadingScreenState->bIsMainMenu.store(bIsMainMenu);
	ActiveLoadingScreenState->bMapLoaded.store(false);
	ActiveLoadingScreenState->StartPlatformSeconds = FPlatformTime::Seconds();
	ActiveLoadingScreenState->InitialPSOs.store(FShaderPipelineCache::NumPrecompilesRemaining());

	if (bIsMainMenu)
	{
		ActiveLoadingScreenState->MapTitle = TEXT("主菜单");
	}
	else if (!PendingPreloadMapDisplayName.IsEmpty())
	{
		ActiveLoadingScreenState->MapTitle = PendingPreloadMapDisplayName.ToString();
	}
	else
	{
		ActiveLoadingScreenState->MapTitle = FPackageName::GetShortName(MapName);
	}

	FLoadingScreenAttributes LoadingScreen;
	LoadingScreen.bAutoCompleteWhenLoadingCompletes = true;
	LoadingScreen.bMoviesAreSkippable = false;
	LoadingScreen.MinimumLoadingScreenDisplayTime = bIsMainMenu ? 0.5f : 2.2f;
	LoadingScreen.WidgetLoadingScreen = SNew(SLSLoadingScreenWidget).SharedState(ActiveLoadingScreenState);

	GetMoviePlayer()->SetupLoadingScreen(LoadingScreen);
}

void ULSGameInstance::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (ActiveLoadingScreenState.IsValid())
	{
		ActiveLoadingScreenState->bMapLoaded.store(true);
	}

	if (!IsRunningDedicatedServer() && FShaderPipelineCache::NumPrecompilesRemaining() > 0)
	{
		FShaderPipelineCache::SetBatchMode(FShaderPipelineCache::BatchMode::Fast);
	}
}

void ULSGameInstance::OpenMainMenuLevel(const UObject* WorldContextObject)
{
	const UObject* Context = WorldContextObject ? WorldContextObject : this;
	UGameplayStatics::SetGamePaused(Context, false);
	if (!MainMenuLevelName.IsNone())
	{
		UGameplayStatics::OpenLevel(Context, MainMenuLevelName);
	}
}

FText ULSGameInstance::GetHazardDisplayName(ELSHazardDifficulty Hazard)
{
	switch (Hazard)
	{
	case ELSHazardDifficulty::Low:
		return FText::FromString(TEXT("简单"));
	case ELSHazardDifficulty::Medium:
		return FText::FromString(TEXT("普通"));
	case ELSHazardDifficulty::Hard:
		return FText::FromString(TEXT("困难"));
	case ELSHazardDifficulty::Extreme:
		return FText::FromString(TEXT("极难"));
	default:
		return FText::FromString(TEXT("普通"));
	}
}

FText ULSGameInstance::GetHazardBrief(ELSHazardDifficulty Hazard)
{
	switch (Hazard)
	{
	case ELSHazardDifficulty::Low:
		return FText::FromString(TEXT("记录为简单难度，适合熟悉基础操作与武器手感。"));
	case ELSHazardDifficulty::Medium:
		return FText::FromString(TEXT("标准参数配置，按地图默认波次强度开局。"));
	case ELSHazardDifficulty::Hard:
		return FText::FromString(TEXT("记录为困难难度并写入结算统计。"));
	case ELSHazardDifficulty::Extreme:
		return FText::FromString(TEXT("记录为极难难度并写入结算统计。"));
	default:
		return FText::GetEmpty();
	}
}
