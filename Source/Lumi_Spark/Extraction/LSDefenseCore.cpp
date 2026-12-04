#include "Extraction/LSDefenseCore.h"
#include "Character/LSCharacterBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Core/LSDebugHelpers.h"
#include "Core/Lumi_SparkGameMode.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ALSDefenseCore::ALSDefenseCore()
{
	bReplicates = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	// 胶囊中心位于地面上方 90cm，与怪物胶囊中心高度一致，保证 AI 近战可直接贴近出招
	CoreCollision = CreateDefaultSubobject<UCapsuleComponent>(TEXT("CoreCollision"));
	CoreCollision->InitCapsuleSize(60.0f, 90.0f);
	CoreCollision->SetCollisionObjectType(ECC_WorldDynamic);
	CoreCollision->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CoreCollision->SetCollisionResponseToAllChannels(ECR_Block);
	CoreCollision->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CoreCollision->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CoreCollision->CanCharacterStepUpOn = ECB_No;
	// 防止核心胶囊体在 NavMesh 中挖出超过 AI 默认投影半径的空洞，导致寻路报 goal_off_navmesh
	CoreCollision->SetCanEverAffectNavigation(false);
	RootComponent = CoreCollision;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeFinder(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	PedestalMesh->SetupAttachment(RootComponent);
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PedestalMesh->SetCanEverAffectNavigation(false);
	PedestalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -82.0f));
	PedestalMesh->SetRelativeScale3D(FVector(1.6f, 1.6f, 0.16f));
	if (CylinderFinder.Succeeded())
	{
		PedestalMesh->SetStaticMesh(CylinderFinder.Object);
	}
	if (BasicMatFinder.Succeeded())
	{
		PedestalMesh->SetMaterial(0, BasicMatFinder.Object);
	}

	CrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalMesh"));
	CrystalMesh->SetupAttachment(RootComponent);
	CrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrystalMesh->SetCanEverAffectNavigation(false);
	CrystalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 15.0f));
	CrystalMesh->SetRelativeScale3D(FVector(0.75f, 0.75f, 1.25f));
	if (ConeFinder.Succeeded())
	{
		CrystalMesh->SetStaticMesh(ConeFinder.Object);
	}
	if (BasicMatFinder.Succeeded())
	{
		CrystalMesh->SetMaterial(0, BasicMatFinder.Object);
	}

	HaloRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HaloRingMesh"));
	HaloRingMesh->SetupAttachment(RootComponent);
	HaloRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HaloRingMesh->SetCanEverAffectNavigation(false);
	HaloRingMesh->SetRelativeLocation(FVector(0.0f, 0.0f, -15.0f));
	HaloRingMesh->SetRelativeScale3D(FVector(1.25f, 1.25f, 0.06f));
	if (SphereFinder.Succeeded())
	{
		HaloRingMesh->SetStaticMesh(SphereFinder.Object);
	}
	if (BasicMatFinder.Succeeded())
	{
		HaloRingMesh->SetMaterial(0, BasicMatFinder.Object);
	}

	CoreLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CoreLight"));
	CoreLight->SetupAttachment(RootComponent);
	CoreLight->SetRelativeLocation(FVector(0.0f, 0.0f, 35.0f));
	CoreLight->SetLightColor(FColor(50, 240, 210));
	CoreLight->SetIntensity(3200.0f);
	CoreLight->SetAttenuationRadius(680.0f);

	HealthLabelText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("HealthLabelText"));
	HealthLabelText->SetupAttachment(RootComponent);
	HealthLabelText->SetRelativeLocation(FVector(0.0f, 0.0f, 130.0f));
	HealthLabelText->SetHorizontalAlignment(EHTA_Center);
	HealthLabelText->SetVerticalAlignment(EVRTA_TextCenter);
	HealthLabelText->SetWorldSize(32.0f);
	HealthLabelText->SetTextRenderColor(FColor(80, 255, 220));
	HealthLabelText->SetText(FText::FromString(TEXT("CORE 1500 / 1500")));

	CoreDisplayName = FText::FromString(TEXT("防守核心"));
}

void ALSDefenseCore::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ALSDefenseCore, CurrentHealth);
	DOREPLIFETIME(ALSDefenseCore, bIsDestroyed);
}

void ALSDefenseCore::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		MaxHealth = FMath::Max(100.0f, MaxHealth);
		CurrentHealth = MaxHealth;
		bIsDestroyed = false;
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		if (CrystalMesh && CrystalMesh->GetMaterial(0))
		{
			CrystalDynMat = CrystalMesh->CreateAndSetMaterialInstanceDynamic(0);
		}
		if (HaloRingMesh && HaloRingMesh->GetMaterial(0))
		{
			HaloDynMat = HaloRingMesh->CreateAndSetMaterialInstanceDynamic(0);
		}
	}

	UpdateVisualAppearance();
}

void ALSDefenseCore::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (!bIsDestroyed)
	{
		VisualPulseTime += DeltaTime;
		if (CrystalMesh)
		{
			CrystalMesh->SetRelativeLocation(FVector(0.0f, 0.0f, 15.0f + FMath::Sin(VisualPulseTime * 2.4f) * 8.0f));
			CrystalMesh->AddRelativeRotation(FRotator(0.0f, 45.0f * DeltaTime, 0.0f));
		}
	}

	if (HitFlashAlpha > 0.0f)
	{
		HitFlashAlpha = FMath::Max(0.0f, HitFlashAlpha - DeltaTime * 4.5f);
		UpdateVisualAppearance();
	}
}

void ALSDefenseCore::ResetCoreHealth()
{
	if (!HasAuthority())
	{
		return;
	}

	Tags.Remove(TEXT("State.Dead"));
	bIsDestroyed = false;
	CurrentHealth = FMath::Max(100.0f, MaxHealth);
	OnRep_HealthState();
}

float ALSDefenseCore::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	if (!HasAuthority() || bIsDestroyed || DamageAmount <= 0.0f)
	{
		return 0.0f;
	}

	// 严禁玩家自己的子弹、手雷误伤防守核心
	AActor* InstigatorPawn = EventInstigator ? EventInstigator->GetPawn() : nullptr;
	if (Cast<ALSCharacterBase>(InstigatorPawn) || Cast<ALSCharacterBase>(DamageCauser))
	{
		return 0.0f;
	}

	const float ActualDamage = FMath::Min(CurrentHealth, DamageAmount);
	CurrentHealth = FMath::Max(0.0f, CurrentHealth - ActualDamage);

	const bool bDestroyedNow = (CurrentHealth <= KINDA_SMALL_NUMBER);
	if (bDestroyedNow)
	{
		CurrentHealth = 0.0f;
		bIsDestroyed = true;
		Tags.AddUnique(TEXT("State.Dead"));
	}

	OnCoreHealthChanged.Broadcast(CurrentHealth, MaxHealth, ActualDamage);
	OnRep_HealthState();
	Multicast_PlayHitFeedback(bDestroyedNow);

	if (bDestroyedNow)
	{
		UE_LOG(LogTemp, Warning, TEXT("[防守核心] %s 已被摧毁！"), *GetName());
		LS_SCREEN_DEBUG(2040, 5.0f, FColor::Red, TEXT("防守核心已被摧毁！"));

		OnCoreDestroyed.Broadcast(this);

		if (bTriggerRaidDefeatOnDestroy)
		{
			if (ALumi_SparkGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ALumi_SparkGameMode>() : nullptr)
			{
				GM->NotifyDefenseCoreDestroyed(this);
			}
		}
	}

	return ActualDamage;
}

void ALSDefenseCore::OnRep_HealthState()
{
	UpdateVisualAppearance();
}

void ALSDefenseCore::Multicast_PlayHitFeedback_Implementation(bool bDestroyedNow)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	HitFlashAlpha = 1.0f;
	UpdateVisualAppearance();

	USoundBase* SoundToPlay = bDestroyedNow ? CoreDestroyedSound.Get() : CoreHitSound.Get();
	if (SoundToPlay)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SoundToPlay, GetActorLocation(), 0.9f);
	}
}

void ALSDefenseCore::UpdateVisualAppearance()
{
	const float Ratio = GetHealthRatio();

	FLinearColor BaseColor(0.16f, 0.95f, 0.80f, 1.0f);
	if (bIsDestroyed)
	{
		BaseColor = FLinearColor(0.22f, 0.08f, 0.08f, 1.0f);
	}
	else if (Ratio <= 0.30f)
	{
		BaseColor = FLinearColor(1.0f, 0.25f, 0.15f, 1.0f);
	}
	else if (Ratio <= 0.60f)
	{
		BaseColor = FLinearColor(1.0f, 0.72f, 0.20f, 1.0f);
	}

	const FLinearColor FinalColor = FMath::Lerp(BaseColor, FLinearColor(1.0f, 0.18f, 0.10f, 1.0f), HitFlashAlpha);

	if (CrystalDynMat)
	{
		CrystalDynMat->SetVectorParameterValue(FName("Color"), FinalColor);
	}
	if (HaloDynMat)
	{
		HaloDynMat->SetVectorParameterValue(FName("Color"), FinalColor);
	}
	if (CoreLight)
	{
		CoreLight->SetLightColor(FinalColor.ToFColor(true));
		CoreLight->SetIntensity(bIsDestroyed ? 400.0f : 3200.0f);
	}

	if (HealthLabelText)
	{
		if (bIsDestroyed)
		{
			HealthLabelText->SetTextRenderColor(FColor(255, 70, 70));
			HealthLabelText->SetText(FText::FromString(TEXT("CORE DESTROYED")));
		}
		else
		{
			const FColor TextColor = (Ratio <= 0.30f) ? FColor(255, 85, 75) : (Ratio <= 0.60f ? FColor(255, 200, 70) : FColor(80, 255, 220));
			HealthLabelText->SetTextRenderColor(TextColor);
			HealthLabelText->SetText(FText::FromString(FString::Printf(TEXT("CORE  %.0f / %.0f  (%.0f%%)"), CurrentHealth, MaxHealth, Ratio * 100.0f)));
		}
	}
}
