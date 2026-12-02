#include "Core/LSGameInstance.h"
#include "Kismet/GameplayStatics.h"

ULSGameInstance::ULSGameInstance()
{
	EnsureDefaultMapCatalog();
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
	OutpostMap.DisplayName = FText::FromString(TEXT("孤星前哨区 · 试炼场"));
	OutpostMap.RegionCode = FText::FromString(TEXT("REGION 01 · LUMI OUTPOST"));
	OutpostMap.Description = FText::FromString(TEXT(
		"外围蚀光遗迹测试战区。使用冰枪附着与火榴弹触发 2.0x 融化反应压制敌群；\n"
		"区域内存活敌人会延长撤离读条时间，清敌可实时削减惩罚并携带战利品安全撤离。"));
	OutpostMap.LevelPath = TEXT("/Game/ThirdPerson/Maps/ThirdPersonMap");
	OutpostMap.DefaultHazard = ELSHazardDifficulty::Medium;
	OutpostMap.ThemeColor = FLinearColor(0.24f, 0.85f, 0.94f, 1.0f);
	OutpostMap.bIsUnlocked = true;
	AvailableMaps.Add(MoveTemp(OutpostMap));

	// 2 号战区：未来扩展占位（展示多战区框架且诚实标明未开放）
	FLSRaidMapInfo AbyssMap;
	AbyssMap.MapId = TEXT("Zone_02_Abyss");
	AbyssMap.DisplayName = FText::FromString(TEXT("深渊裂隙 · 核心区"));
	AbyssMap.RegionCode = FText::FromString(TEXT("REGION 02 · ABYSS CORE [LOCKED]"));
	AbyssMap.Description = FText::FromString(TEXT(
		"后续扩展战区预留槽位：高浓度地脉侵蚀与精英首领巢穴（当前版本尚未开放）。"));
	AbyssMap.LevelPath = NAME_None;
	AbyssMap.DefaultHazard = ELSHazardDifficulty::Hard;
	AbyssMap.ThemeColor = FLinearColor(0.92f, 0.45f, 0.25f, 1.0f);
	AbyssMap.bIsUnlocked = false;
	AvailableMaps.Add(MoveTemp(AbyssMap));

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
	UGameplayStatics::OpenLevel(Context, MapInfo.LevelPath);
	return true;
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
		return FText::FromString(TEXT("低危 · LOW"));
	case ELSHazardDifficulty::Medium:
		return FText::FromString(TEXT("中等 · MEDIUM"));
	case ELSHazardDifficulty::Hard:
		return FText::FromString(TEXT("困难 · HARD"));
	case ELSHazardDifficulty::Extreme:
		return FText::FromString(TEXT("高危 · EXTREME"));
	default:
		return FText::FromString(TEXT("中等 · MEDIUM"));
	}
}

FText ULSGameInstance::GetHazardBrief(ELSHazardDifficulty Hazard)
{
	switch (Hazard)
	{
	case ELSHazardDifficulty::Low:
		return FText::FromString(TEXT("侦察协议：作为外围低危行动记录入本局战报，适合熟悉枪械与元素反应。"));
	case ELSHazardDifficulty::Medium:
		return FText::FromString(TEXT("标准协议：作为常规搜打撤行动记录入本局战报，按地图默认生态部署。"));
	case ELSHazardDifficulty::Hard:
		return FText::FromString(TEXT("高压协议：标记为困难行动等级并写入撤离战报（后续可扩展刷怪强度倍率）。"));
	case ELSHazardDifficulty::Extreme:
		return FText::FromString(TEXT("极限协议：标记为高危行动等级并写入撤离战报（后续可扩展侵蚀与精英倍率）。"));
	default:
		return FText::GetEmpty();
	}
}
