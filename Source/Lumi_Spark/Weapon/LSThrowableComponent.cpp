#include "LSThrowableComponent.h"
#include "Weapon/LSGrenadeBase.h"
#include "Character/LSCharacterBase.h"
#include "Core/LSTypes.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/GameplayStaticsTypes.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ULSThrowableComponent::ULSThrowableComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // 初始休眠，按住 E / G 才激活 Tick
	SetIsReplicatedByDefault(true);

	// 战术道具默认装配：引力涡流聚怪手雷 (ALSGrenade_Anemo)
	DefaultGrenadeClass = ALSGrenade_Anemo::StaticClass();

	// 绑定引擎基础几何体与 ISM 兼容材质，保证 Shipping 打包版 Cooker 必定收录
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMeshFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMeshFinder.Succeeded())
	{
		TrajectorySegmentMesh = CylinderMeshFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMeshFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMeshFinder.Succeeded())
	{
		ImpactMarkerMesh = SphereMeshFinder.Object;
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BasicMatFinder.Succeeded())
	{
		TrajectoryMaterial = BasicMatFinder.Object;
	}
}

void ULSThrowableComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULSThrowableComponent, CurrentGrenadeCount);
}

void ULSThrowableComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(false);
}

void ULSThrowableComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bIsAimingThrow = false;
	SetComponentTickEnabled(false);

	auto DestroyVisualComp = [](UPrimitiveComponent* Comp)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	};
	DestroyVisualComp(TrajectoryArcISM);
	DestroyVisualComp(LandingRingISM);
	DestroyVisualComp(LandingPointMesh);
	TrajectoryArcISM = nullptr;
	LandingRingISM = nullptr;
	LandingPointMesh = nullptr;

	Super::EndPlay(EndPlayReason);
}

void ULSThrowableComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bIsAimingThrow)
	{
		UpdateTrajectoryPrediction();
	}
}

bool ULSThrowableComponent::CanThrow() const
{
	if (CurrentGrenadeCount <= 0) return false;
	if (GetWorld() && (GetWorld()->GetTimeSeconds() - LastThrowTime) < ThrowCooldown) return false;
	return true;
}

void ULSThrowableComponent::AddGrenades(int32 Amount)
{
	if (Amount <= 0) return;
	CurrentGrenadeCount = FMath::Clamp(CurrentGrenadeCount + Amount, 0, MaxGrenadeCount);
	OnRep_CurrentGrenadeCount();
}

void ULSThrowableComponent::StartAimingThrow()
{
	if (!CanThrow()) return;

	bIsAimingThrow = true;
	SetComponentTickEnabled(true); // 激活 Tick 刷新抛物线

	if (ALSCharacterBase* Char = Cast<ALSCharacterBase>(GetOwner()))
	{
		Char->AddGameplayTag(LSTags::TAG_State_AimingThrow);
	}

	// 按下瞬间立刻计算一帧轨迹，避免首帧等待下一次 Tick 才出现
	UpdateTrajectoryPrediction();
}

void ULSThrowableComponent::StopAimingThrow(bool bCancel)
{
	if (!bIsAimingThrow) return;

	bIsAimingThrow = false;
	SetComponentTickEnabled(false); // 投掷完成立即关闭 Tick 节省性能
	HideTrajectoryVisuals();

	if (ALSCharacterBase* Char = Cast<ALSCharacterBase>(GetOwner()))
	{
		Char->RemoveGameplayTag(LSTags::TAG_State_AimingThrow);
	}

	if (bCancel)
	{
		OnThrowTrajectoryUpdated.Broadcast(TArray<FVector>(), FHitResult(), false);
		return;
	}

	if (!CanThrow()) return;

	FVector LaunchOrigin;
	FVector LaunchVelocity;
	if (GetLaunchOriginAndVelocity(LaunchOrigin, LaunchVelocity))
	{
		Server_ThrowGrenade(LaunchOrigin, LaunchVelocity);
	}

	OnThrowTrajectoryUpdated.Broadcast(TArray<FVector>(), FHitResult(), false);
}

bool ULSThrowableComponent::GetLaunchOriginAndVelocity(FVector& OutOrigin, FVector& OutVelocity) const
{
	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar) return false;

	FVector CamLoc;
	FRotator CamRot;
	if (APlayerController* PC = Cast<APlayerController>(OwnerChar->GetController()))
	{
		PC->GetPlayerViewPoint(CamLoc, CamRot);
	}
	else
	{
		CamLoc = OwnerChar->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
		CamRot = OwnerChar->GetActorRotation();
	}

	const FVector CamDir = CamRot.Vector();
	const FVector CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	const FVector CamFlatForward = FVector::VectorPlaneProject(CamDir, FVector::UpVector)
		.GetSafeNormal(UE_SMALL_NUMBER, OwnerChar->GetActorForwardVector());

	// 1. 起抛点放在角色右肩/右手前方，避免抛物线沿着摄像机光轴投影成准星正中一条竖线
	OutOrigin = OwnerChar->GetActorLocation() + (CamRight * 34.0f) + (CamFlatForward * 38.0f) + FVector(0.0f, 0.0f, 54.0f);

	// 2. 沿准星射线探测落点目标（跳过角色身后的碰撞），保证右手抛出的弧线准确落向准星位置
	FVector AimTargetPoint = CamLoc + (CamDir * 2200.0f);
	if (const UWorld* World = GetWorld())
	{
		FHitResult AimHit;
		FCollisionQueryParams QueryParams;
		QueryParams.AddIgnoredActor(OwnerChar);

		const float MinTraceStartDist = FMath::Max(0.0f, FVector::DotProduct(OwnerChar->GetActorLocation() - CamLoc, CamDir) + 30.0f);
		const FVector TraceStart = CamLoc + (CamDir * MinTraceStartDist);
		const FVector TraceEnd = CamLoc + (CamDir * 3000.0f);
		if (World->LineTraceSingleByChannel(AimHit, TraceStart, TraceEnd, PredictionTraceChannel, QueryParams))
		{
			AimTargetPoint = AimHit.ImpactPoint;
		}
	}

	// 3. 按固定抛速 ThrowForce 解算低弧弹道，确保与 ALSGrenadeBase::MaxSpeed 一致
	UGameplayStatics::FSuggestProjectileVelocityParameters SuggestParams(this, OutOrigin, AimTargetPoint, ThrowForce);
	SuggestParams.bFavorHighArc = false;
	SuggestParams.TraceOption = ESuggestProjVelocityTraceOption::DoNotTrace;
	SuggestParams.bAcceptClosestOnNoSolutions = true;

	if (!UGameplayStatics::SuggestProjectileVelocity(SuggestParams, OutVelocity) || OutVelocity.IsNearlyZero())
	{
		const FVector DirectDir = (AimTargetPoint - OutOrigin).GetSafeNormal();
		OutVelocity = (DirectDir + FVector(0.0f, 0.0f, 0.14f)).GetSafeNormal() * ThrowForce;
	}

	return true;
}

void ULSThrowableComponent::UpdateTrajectoryPrediction()
{
	FVector LaunchOrigin;
	FVector LaunchVelocity;
	if (!GetLaunchOriginAndVelocity(LaunchOrigin, LaunchVelocity)) return;

	FPredictProjectilePathParams Params;
	Params.StartLocation = LaunchOrigin;
	Params.LaunchVelocity = LaunchVelocity;
	Params.bTraceWithCollision = true;
	Params.ProjectileRadius = 14.0f;
	Params.MaxSimTime = MaxSimTime;
	Params.bTraceWithChannel = true;
	Params.TraceChannel = PredictionTraceChannel;
	Params.ActorsToIgnore.Add(GetOwner());
	Params.SimFrequency = 20.0f;
	Params.bTraceComplex = false;

	FPredictProjectilePathResult Result;
	const bool bHit = UGameplayStatics::PredictProjectilePath(this, Params, Result);

	TArray<FVector> PathPoints;
	PathPoints.Reserve(Result.PathData.Num());
	for (const FPredictProjectilePathPointData& Point : Result.PathData)
	{
		PathPoints.Add(Point.Location);
	}

	UpdateTrajectoryVisuals(PathPoints, Result.HitResult, bHit);

	OnThrowTrajectoryUpdated.Broadcast(PathPoints, Result.HitResult, bHit);
}

void ULSThrowableComponent::ConfigureVisualPrimitive(UPrimitiveComponent* PrimComp, UMaterialInterface* Material) const
{
	if (!PrimComp)
	{
		return;
	}

	// 使用绝对世界变换，确保人物移动/转身时实例坐标系不会被角色双重变换
	PrimComp->SetUsingAbsoluteLocation(true);
	PrimComp->SetUsingAbsoluteRotation(true);
	PrimComp->SetUsingAbsoluteScale(true);
	PrimComp->SetWorldTransform(FTransform::Identity);
	PrimComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimComp->SetCollisionResponseToAllChannels(ECR_Ignore);
	PrimComp->SetGenerateOverlapEvents(false);
	PrimComp->SetCastShadow(false);
	PrimComp->bCastDynamicShadow = false;
	PrimComp->bAffectDistanceFieldLighting = false;
	PrimComp->bAffectDynamicIndirectLighting = false;
	PrimComp->SetReceivesDecals(false);
	PrimComp->SetCanEverAffectNavigation(false);
	PrimComp->SetVisibility(false);

	if (Material)
	{
		PrimComp->SetMaterial(0, Material);
	}
}

void ULSThrowableComponent::EnsureTrajectoryVisualComponents()
{
	AActor* OwnerActor = GetOwner();
	APawn* OwnerPawn = Cast<APawn>(OwnerActor);
	if (!OwnerActor || !OwnerActor->GetRootComponent() || !OwnerPawn || !OwnerPawn->IsLocallyControlled() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	auto CreateTintedDynamicMat = [this](const FLinearColor& Tint) -> UMaterialInterface*
	{
		if (!TrajectoryMaterial)
		{
			return nullptr;
		}
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(TrajectoryMaterial, this);
		if (MID)
		{
			MID->SetVectorParameterValue(FName("Color"), Tint);
			MID->SetScalarParameterValue(FName("Roughness"), 1.0f);
		}
		return MID;
	};

	if (!TrajectoryArcISM && TrajectorySegmentMesh)
	{
		TrajectoryArcISM = NewObject<UInstancedStaticMeshComponent>(OwnerActor, NAME_None, RF_Transient);
		TrajectoryArcISM->SetStaticMesh(TrajectorySegmentMesh);
		TrajectoryArcISM->SetupAttachment(OwnerActor->GetRootComponent());
		ConfigureVisualPrimitive(TrajectoryArcISM, CreateTintedDynamicMat(TrajectoryArcColor));
		TrajectoryArcISM->RegisterComponent();
	}

	if (!LandingRingISM && TrajectorySegmentMesh)
	{
		LandingRingISM = NewObject<UInstancedStaticMeshComponent>(OwnerActor, NAME_None, RF_Transient);
		LandingRingISM->SetStaticMesh(TrajectorySegmentMesh);
		LandingRingISM->SetupAttachment(OwnerActor->GetRootComponent());
		ConfigureVisualPrimitive(LandingRingISM, CreateTintedDynamicMat(LandingRingColor));
		LandingRingISM->RegisterComponent();
	}

	if (!LandingPointMesh && ImpactMarkerMesh)
	{
		LandingPointMesh = NewObject<UStaticMeshComponent>(OwnerActor, NAME_None, RF_Transient);
		LandingPointMesh->SetStaticMesh(ImpactMarkerMesh);
		LandingPointMesh->SetupAttachment(OwnerActor->GetRootComponent());
		ConfigureVisualPrimitive(LandingPointMesh, CreateTintedDynamicMat(LandingPointColor));
		LandingPointMesh->RegisterComponent();
	}
}

void ULSThrowableComponent::UpdateTrajectoryVisuals(const TArray<FVector>& PathPoints, const FHitResult& HitResult, bool bHit)
{
	EnsureTrajectoryVisualComponents();

	// 1. 刷新抛物线虚线弧段实例（Cylinder 默认高 100cm、直径 100cm，沿局部 Z 轴延伸）
	if (TrajectoryArcISM)
	{
		TrajectoryArcISM->ClearInstances();
		if (PathPoints.Num() >= 2)
		{
			TArray<FTransform> ArcTransforms;
			ArcTransforms.Reserve(PathPoints.Num() - 1);

			const float DiameterScale = FMath::Max(0.5f, TrajectoryTubeDiameter) / 100.0f;
			const float FillRatio = FMath::Clamp(TrajectoryDashFillRatio, 0.25f, 1.05f);

			for (int32 i = 0; i < PathPoints.Num() - 1; ++i)
			{
				const FVector& P0 = PathPoints[i];
				const FVector& P1 = PathPoints[i + 1];
				const FVector SegmentDelta = P1 - P0;
				const float SegmentLen = SegmentDelta.Size();
				if (SegmentLen <= 1.0f)
				{
					continue;
				}

				const FVector SegmentDir = SegmentDelta / SegmentLen;
				const FQuat SegmentRot = FRotationMatrix::MakeFromZ(SegmentDir).ToQuat();
				const FVector SegmentMid = (P0 + P1) * 0.5f;
				const FVector SegmentScale(DiameterScale, DiameterScale, (SegmentLen * FillRatio) / 100.0f);
				ArcTransforms.Emplace(SegmentRot, SegmentMid, SegmentScale);
			}

			if (!ArcTransforms.IsEmpty())
			{
				TrajectoryArcISM->AddInstances(ArcTransforms, false, true);
				TrajectoryArcISM->SetVisibility(true);
			}
			else
			{
				TrajectoryArcISM->SetVisibility(false);
			}
		}
		else
		{
			TrajectoryArcISM->SetVisibility(false);
		}
	}

	// 2. 刷新落点贴地圆环与中心落点标（沿表面法线略微抬高 2.5cm 避免与白模地面 Z-Fighting 闪烁）
	if (bHit)
	{
		const FVector HitNormal = HitResult.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector RingCenter = HitResult.ImpactPoint + HitNormal * 2.5f;

		if (LandingRingISM)
		{
			LandingRingISM->ClearInstances();

			const int32 SegCount = FMath::Clamp(LandingRingSegments, 8, 64);
			const FMatrix BasisMatrix = FRotationMatrix::MakeFromZ(HitNormal);
			const FVector TangentX = BasisMatrix.GetScaledAxis(EAxis::X);
			const FVector TangentY = BasisMatrix.GetScaledAxis(EAxis::Y);
			const float RingDiameterScale = FMath::Max(0.5f, TrajectoryTubeDiameter * 0.85f) / 100.0f;

			TArray<FTransform> RingTransforms;
			RingTransforms.Reserve(SegCount);

			for (int32 s = 0; s < SegCount; ++s)
			{
				const float Angle0 = (2.0f * PI * static_cast<float>(s)) / static_cast<float>(SegCount);
				const float Angle1 = (2.0f * PI * static_cast<float>(s + 1)) / static_cast<float>(SegCount);

				const FVector Point0 = RingCenter + (TangentX * FMath::Cos(Angle0) + TangentY * FMath::Sin(Angle0)) * LandingRingRadius;
				const FVector Point1 = RingCenter + (TangentX * FMath::Cos(Angle1) + TangentY * FMath::Sin(Angle1)) * LandingRingRadius;
				const FVector Chord = Point1 - Point0;
				const float ChordLen = Chord.Size();
				if (ChordLen <= 0.5f)
				{
					continue;
				}

				const FQuat ChordRot = FRotationMatrix::MakeFromZ(Chord / ChordLen).ToQuat();
				const FVector ChordMid = (Point0 + Point1) * 0.5f;
				const FVector ChordScale(RingDiameterScale, RingDiameterScale, (ChordLen * 0.90f) / 100.0f);
				RingTransforms.Emplace(ChordRot, ChordMid, ChordScale);
			}

			if (!RingTransforms.IsEmpty())
			{
				LandingRingISM->AddInstances(RingTransforms, false, true);
				LandingRingISM->SetVisibility(true);
			}
			else
			{
				LandingRingISM->SetVisibility(false);
			}
		}

		if (LandingPointMesh)
		{
			LandingPointMesh->SetWorldLocationAndRotation(RingCenter, FQuat::Identity);
			LandingPointMesh->SetWorldScale3D(FVector(0.07f));
			LandingPointMesh->SetVisibility(true);
		}
	}
	else
	{
		if (LandingRingISM)
		{
			LandingRingISM->ClearInstances();
			LandingRingISM->SetVisibility(false);
		}
		if (LandingPointMesh)
		{
			LandingPointMesh->SetVisibility(false);
		}
	}
}

void ULSThrowableComponent::HideTrajectoryVisuals()
{
	if (TrajectoryArcISM)
	{
		TrajectoryArcISM->ClearInstances();
		TrajectoryArcISM->SetVisibility(false);
	}
	if (LandingRingISM)
	{
		LandingRingISM->ClearInstances();
		LandingRingISM->SetVisibility(false);
	}
	if (LandingPointMesh)
	{
		LandingPointMesh->SetVisibility(false);
	}
}

TSubclassOf<ALSGrenadeBase> ULSThrowableComponent::ResolveGrenadeClass() const
{
	if (DefaultGrenadeClass)
	{
		return DefaultGrenadeClass;
	}
	if (ALSCharacterBase* OwnerChar = Cast<ALSCharacterBase>(GetOwner()))
	{
		const FGameplayTag ElemTag = OwnerChar->GetCharacterElementTag();
		if (ElemTag == LSTags::TAG_Element_Pyro) return ALSGrenade_Pyro::StaticClass();
		if (ElemTag == LSTags::TAG_Element_Hydro) return ALSGrenade_Hydro::StaticClass();
		if (ElemTag == LSTags::TAG_Element_Cryo) return ALSGrenade_Cryo::StaticClass();
		if (ElemTag == LSTags::TAG_Element_Electro) return ALSGrenade_Electro::StaticClass();
		if (ElemTag == LSTags::TAG_Element_Anemo) return ALSGrenade_Anemo::StaticClass();
	}
	return ALSGrenade_Anemo::StaticClass();
}

void ULSThrowableComponent::Server_ThrowGrenade_Implementation(FVector LaunchOrigin, FVector LaunchVelocity)
{
	if (!CanThrow()) return;

	CurrentGrenadeCount = FMath::Max(0, CurrentGrenadeCount - 1);
	LastThrowTime = GetWorld()->GetTimeSeconds();
	OnRep_CurrentGrenadeCount();

	TSubclassOf<ALSGrenadeBase> GrenadeClassToSpawn = ResolveGrenadeClass();
	if (!GrenadeClassToSpawn) return;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = GetOwner();
	SpawnParams.Instigator = Cast<APawn>(GetOwner());
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	FRotator SpawnRot = LaunchVelocity.Rotation();
	if (ALSGrenadeBase* Grenade = GetWorld()->SpawnActor<ALSGrenadeBase>(GrenadeClassToSpawn, LaunchOrigin, SpawnRot, SpawnParams))
	{
		if (UProjectileMovementComponent* ProjComp = Grenade->GetProjectileMovement())
		{
			ProjComp->Velocity = LaunchVelocity;
		}
	}
}

void ULSThrowableComponent::OnRep_CurrentGrenadeCount()
{
	OnGrenadeCountChanged.Broadcast(CurrentGrenadeCount, MaxGrenadeCount);
}