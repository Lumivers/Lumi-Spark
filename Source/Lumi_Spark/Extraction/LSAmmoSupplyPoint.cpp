#include "Extraction/LSAmmoSupplyPoint.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"
#include "Character/LSCharacterBase.h"
#include "Weapon/LSWeaponComponent.h"
#include "Core/LSDebugHelpers.h"
#include "Sound/SoundAttenuation.h"

ALSAmmoSupplyPoint::ALSAmmoSupplyPoint()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	SupplyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SupplyMesh"));
	SupplyMesh->SetupAttachment(RootComponent);
	SupplyMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SupplyMesh->SetCollisionResponseToAllChannels(ECR_Block);
	SupplyMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultBoxMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (DefaultBoxMesh.Succeeded())
	{
		SupplyMesh->SetStaticMesh(DefaultBoxMesh.Object);
		SupplyMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 22.5f));
		SupplyMesh->SetRelativeScale3D(FVector(0.9f, 0.55f, 0.45f));
	}

	// 略大于模型的视线检测盒，提升准星交互拾取容错率
	InteractionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBox"));
	InteractionBox->SetupAttachment(RootComponent);
	InteractionBox->SetRelativeLocation(FVector(0.0f, 0.0f, 45.0f));
	InteractionBox->SetBoxExtent(FVector(70.0f, 55.0f, 50.0f));
	InteractionBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	StatusLabelText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StatusLabelText"));
	StatusLabelText->SetupAttachment(RootComponent);
	StatusLabelText->SetRelativeLocation(FVector(0.0f, 0.0f, 95.0f));
	StatusLabelText->SetHorizontalAlignment(EHTA_Center);
	StatusLabelText->SetVerticalAlignment(EVRTA_TextCenter);
	StatusLabelText->SetWorldSize(26.0f);
	StatusLabelText->SetTextRenderColor(FColor(90, 225, 255));
	StatusLabelText->SetText(FText::FromString(TEXT("AMMO SUPPLY")));

	SupplyDisplayName = FText::FromString(TEXT("战术弹药补给箱"));
}

void ALSAmmoSupplyPoint::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALSAmmoSupplyPoint, RemainingUses);
	DOREPLIFETIME(ALSAmmoSupplyPoint, bIsOnCooldown);
	DOREPLIFETIME(ALSAmmoSupplyPoint, CooldownEndWorldTime);
}

void ALSAmmoSupplyPoint::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		RemainingUses = MaxUses;
		bIsOnCooldown = false;
		CooldownEndWorldTime = 0.0;
	}

	UpdateVisualState();
}

void ALSAmmoSupplyPoint::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CooldownTimerHandle);
		World->GetTimerManager().ClearTimer(LabelRefreshTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

bool ALSAmmoSupplyPoint::IsAvailable() const
{
	if (IsDepleted())
	{
		return false;
	}
	if (bIsOnCooldown)
	{
		return false;
	}
	return true;
}

float ALSAmmoSupplyPoint::GetRemainingCooldown() const
{
	if (!bIsOnCooldown)
	{
		return 0.0f;
	}
	return FMath::Max(0.0f, static_cast<float>(CooldownEndWorldTime - GetSyncedWorldTime()));
}

bool ALSAmmoSupplyPoint::CanInteract(AActor* Interactor) const
{
	if (!IsAvailable() || !Interactor)
	{
		return false;
	}

	const ALSCharacterBase* Char = Cast<ALSCharacterBase>(Interactor);
	if (!Char || Char->IsDead() || Char->IsDowned())
	{
		return false;
	}

	const ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent();
	return WeaponComp && WeaponComp->NeedsAnyAmmo();
}

FText ALSAmmoSupplyPoint::GetInteractPrompt(AActor* Interactor) const
{
	const FString ActionPrefix = (InteractDuration > 0.0f)
		? FString::Printf(TEXT("长按 [F] 补充弹药 (%.1fs)"), InteractDuration)
		: TEXT("按 [F] 补充弹药");

	if (MaxUses > 0)
	{
		return FText::FromString(FString::Printf(TEXT("%s  [%d/%d]"), *ActionPrefix, RemainingUses, MaxUses));
	}

	return FText::FromString(ActionPrefix);
}

FText ALSAmmoSupplyPoint::GetUnavailablePrompt(AActor* Interactor) const
{
	if (IsDepleted())
	{
		return FText::FromString(TEXT("弹药补给箱已耗尽"));
	}

	if (bIsOnCooldown)
	{
		const int32 RemainSec = FMath::CeilToInt(GetRemainingCooldown());
		return FText::FromString(FString::Printf(TEXT("弹药补给箱冷却中 (%ds)"), FMath::Max(1, RemainSec)));
	}

	if (const ALSCharacterBase* Char = Cast<ALSCharacterBase>(Interactor))
	{
		if (const ULSWeaponComponent* WeaponComp = Char->GetWeaponComponent())
		{
			if (!WeaponComp->NeedsAnyAmmo())
			{
				return FText::FromString(TEXT("主副武器备弹已满"));
			}
		}
	}

	return FText::GetEmpty();
}

void ALSAmmoSupplyPoint::OnInteractStart(AActor* Interactor)
{
	if (SupplyStartSound && GetNetMode() != NM_DedicatedServer)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SupplyStartSound, GetActorLocation() + FVector(0.0f, 0.0f, 45.0f), 1.0f, 1.0f, 0.0f, SupplySoundAttenuation);
	}
}

void ALSAmmoSupplyPoint::OnInteractComplete(AActor* Interactor)
{
	if (!HasAuthority() || !CanInteract(Interactor))
	{
		return;
	}

	ALSCharacterBase* Char = Cast<ALSCharacterBase>(Interactor);
	ULSWeaponComponent* WeaponComp = Char ? Char->GetWeaponComponent() : nullptr;
	if (!WeaponComp)
	{
		return;
	}

	const int32 AddedAmmo = WeaponComp->RefillAllWeaponsAmmo(RefillRatio);
	if (AddedAmmo <= 0)
	{
		return;
	}

	// 扣减可用次数并按需进入冷却
	if (MaxUses > 0)
	{
		RemainingUses = FMath::Max(0, RemainingUses - 1);
	}

	if (!IsDepleted() && CooldownDuration > 0.0f)
	{
		bIsOnCooldown = true;
		CooldownEndWorldTime = GetSyncedWorldTime() + static_cast<double>(CooldownDuration);
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(CooldownTimerHandle, this, &ALSAmmoSupplyPoint::HandleCooldownFinished, CooldownDuration, false);
		}
	}

	UpdateVisualState();
	OnAmmoSupplied.Broadcast(Interactor, AddedAmmo);
	Multicast_PlaySupplyFeedback(Interactor, AddedAmmo);

	UE_LOG(LogTemp, Log, TEXT("[弹药补给] %s 为 %s 补充 %d 发备弹 | 剩余次数: %d/%d | 冷却: %.1fs"),
		*GetName(), *Interactor->GetName(), AddedAmmo, RemainingUses, MaxUses, CooldownDuration);
}

void ALSAmmoSupplyPoint::HandleCooldownFinished()
{
	if (!HasAuthority())
	{
		return;
	}

	bIsOnCooldown = false;
	CooldownEndWorldTime = 0.0;
	UpdateVisualState();

	UE_LOG(LogTemp, Log, TEXT("[弹药补给] %s 冷却完成，恢复可用 (剩余次数: %d/%d)"), *GetName(), RemainingUses, MaxUses);
	LS_SCREEN_DEBUG(1205, 2.0f, FColor::Green, TEXT("✅ 弹药补给箱冷却完成，可再次使用！"));
}

void ALSAmmoSupplyPoint::OnRep_SupplyState()
{
	UpdateVisualState();
}

void ALSAmmoSupplyPoint::UpdateVisualState()
{
	if (SupplyMesh)
	{
		const bool bShouldHide = bHideMeshWhenDepleted && IsDepleted();
		SupplyMesh->SetHiddenInGame(bShouldHide);
		SupplyMesh->SetCollisionEnabled(bShouldHide ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}

	if (InteractionBox)
	{
		const bool bDisableBox = bHideMeshWhenDepleted && IsDepleted();
		InteractionBox->SetCollisionEnabled(bDisableBox ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
	}

	RefreshCooldownLabelTimer();

	if (UWorld* World = GetWorld())
	{
		if (bIsOnCooldown && !IsDepleted())
		{
			if (!World->GetTimerManager().IsTimerActive(LabelRefreshTimerHandle))
			{
				World->GetTimerManager().SetTimer(LabelRefreshTimerHandle, this, &ALSAmmoSupplyPoint::RefreshCooldownLabelTimer, 0.5f, true);
			}
		}
		else
		{
			World->GetTimerManager().ClearTimer(LabelRefreshTimerHandle);
		}
	}
}

void ALSAmmoSupplyPoint::RefreshCooldownLabelTimer()
{
	if (!StatusLabelText)
	{
		return;
	}

	if (IsDepleted())
	{
		StatusLabelText->SetTextRenderColor(FColor(140, 140, 140));
		StatusLabelText->SetText(FText::FromString(TEXT("AMMO DEPLETED")));
		return;
	}

	if (bIsOnCooldown)
	{
		const int32 RemainSec = FMath::Max(1, FMath::CeilToInt(GetRemainingCooldown()));
		StatusLabelText->SetTextRenderColor(FColor(255, 190, 75));
		StatusLabelText->SetText(FText::FromString(FString::Printf(TEXT("RECHARGING (%ds)"), RemainSec)));
		return;
	}

	StatusLabelText->SetTextRenderColor(FColor(90, 225, 255));
	if (MaxUses > 0)
	{
		StatusLabelText->SetText(FText::FromString(FString::Printf(TEXT("AMMO SUPPLY [%d/%d]"), RemainingUses, MaxUses)));
	}
	else
	{
		StatusLabelText->SetText(FText::FromString(TEXT("AMMO SUPPLY")));
	}
}

double ALSAmmoSupplyPoint::GetSyncedWorldTime() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const AGameStateBase* GS = World->GetGameState())
		{
			return GS->GetServerWorldTimeSeconds();
		}
		return World->GetTimeSeconds();
	}
	return 0.0;
}

void ALSAmmoSupplyPoint::Multicast_PlaySupplyFeedback_Implementation(AActor* Interactor, int32 AddedAmmo)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FVector EffectLoc = GetActorLocation() + FVector(0.0f, 0.0f, 45.0f);
	if (SupplySound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SupplySound, EffectLoc, 1.0f, 1.0f, 0.0f, SupplySoundAttenuation);
	}
	if (SupplyNiagara)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), SupplyNiagara, EffectLoc, GetActorRotation());
	}
	else if (SupplyEmitter)
	{
		UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), SupplyEmitter, EffectLoc, GetActorRotation());
	}

	if (const APawn* InteractorPawn = Cast<APawn>(Interactor))
	{
		if (InteractorPawn->IsLocallyControlled() && LSDebug::IsScreenDebugEnabled())
		{
			LS_SCREEN_DEBUG(1205, 2.5f, FColor::Cyan,
				FString::Printf(TEXT("🔫 [%s] 已补充 %d 发备弹！"), *SupplyDisplayName.ToString(), AddedAmmo));
		}
	}
}
