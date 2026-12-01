#include "LSLauncherProjectile.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraFunctionLibrary.h"
#include "Sound/SoundAttenuation.h"
#include "DrawDebugHelpers.h"
#include "Combat/LSDamageCalculator.h"
#include "Core/LSEventBus.h"
#include "Character/LSHealthComponent.h"
#include "Element/LSElementComponent.h"
#include "Engine/World.h"
#include "Engine/DamageEvents.h"
#include "Engine/OverlapResult.h"

ALSLauncherProjectile::ALSLauncherProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	CollisionSphere->InitSphereRadius(14.0f);
	// 工程未配置 "Projectile" 碰撞预设，直接显式设置物理与查询阻挡通道，避免退化为纯 Overlap 导致穿人穿墙不引爆
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	CollisionSphere->SetNotifyRigidBodyCollision(true);
	CollisionSphere->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
	CollisionSphere->CanCharacterStepUpOn = ECB_No;
	CollisionSphere->OnComponentHit.AddDynamic(this, &ALSLauncherProjectile::OnProjectileHit);
	RootComponent = CollisionSphere;

	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
	ProjectileMesh->SetupAttachment(CollisionSphere);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// 兜底使用引擎内置球体，确保未建专属弹头蓝图时飞行中也清晰可见
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultOrbMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (DefaultOrbMesh.Succeeded())
	{
		ProjectileMesh->SetStaticMesh(DefaultOrbMesh.Object);
		ProjectileMesh->SetRelativeScale3D(FVector(0.26f));
	}

	ProjectileLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("ProjectileLight"));
	ProjectileLight->SetupAttachment(CollisionSphere);
	ProjectileLight->SetLightColor(FLinearColor(1.0f, 0.36f, 0.06f));
	ProjectileLight->SetIntensity(1800.0f);
	ProjectileLight->SetAttenuationRadius(260.0f);
	ProjectileLight->SetCastShadows(false);

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->InitialSpeed = 2600.0f;
	ProjectileMovement->MaxSpeed = 2600.0f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->Bounciness = 0.25f;
	ProjectileMovement->Friction = 0.5f;
	ProjectileMovement->ProjectileGravityScale = 1.0f;
}

void ALSLauncherProjectile::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(8.0f); // 8 秒保底销毁

	if (ProjectileMovement)
	{
		ProjectileMovement->bShouldBounce = !bExplodeOnAnyHit;
	}

	if (CollisionSphere)
	{
		if (AActor* MyOwner = GetOwner())
		{
			CollisionSphere->IgnoreActorWhenMoving(MyOwner, true);
		}
		if (AActor* MyInstigator = GetInstigator())
		{
			CollisionSphere->IgnoreActorWhenMoving(MyInstigator, true);
		}
	}

	// 为默认球体弹头染上高辨识度的炽热橙红色，方便肉眼追踪抛物线落点（切换至支持 Color 参数的 BasicShapeMaterial）
	if (GetNetMode() != NM_DedicatedServer && ProjectileMesh)
	{
		if (UMaterialInterface* ColorMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
		{
			ProjectileMesh->SetMaterial(0, ColorMat);
		}
		if (ProjectileMesh->GetMaterial(0))
		{
			if (UMaterialInstanceDynamic* DynMat = ProjectileMesh->CreateAndSetMaterialInstanceDynamic(0))
			{
				DynMat->SetVectorParameterValue(FName("Color"), FLinearColor(1.0f, 0.28f, 0.04f, 1.0f));
			}
		}
	}
}

void ALSLauncherProjectile::InitializeProjectile(
	float InDamage,
	FGameplayTag InElement,
	ELSElementGauge InGauge,
	AActor* InShooter,
	UNiagaraSystem* InExplosionNiagara,
	USoundBase* InExplosionSound)
{
	ExplosionDamage = InDamage;
	ElementTag = InElement;
	ElementGauge = InGauge;
	ShooterActor = InShooter;

	if (InExplosionNiagara)
	{
		ExplosionNiagara = InExplosionNiagara;
	}
	if (InExplosionSound)
	{
		ExplosionSound = InExplosionSound;
	}

	if (CollisionSphere && InShooter)
	{
		CollisionSphere->IgnoreActorWhenMoving(InShooter, true);
	}
}

void ALSLauncherProjectile::OnProjectileHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (!HasAuthority() || bHasExploded)
	{
		return;
	}

	// 忽略发射者自身及手中武器碰撞，防止出膛炸脸
	if (OtherActor && (OtherActor == ShooterActor || (ShooterActor && OtherActor->GetOwner() == ShooterActor)))
	{
		return;
	}

	// 默认碰任意目标（敌人、地面、墙体）直接瞬爆；关闭 bExplodeOnAnyHit 时才走延时引信
	if (bExplodeOnAnyHit || (OtherActor && OtherActor->IsA<APawn>()))
	{
		Explode();
		return;
	}

	// 若开启延时引信且撞击到静态掩体/地面，启动延时自爆
	if (!GetWorldTimerManager().IsTimerActive(FuseTimerHandle))
	{
		GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &ALSLauncherProjectile::Explode, FuseDelay, false);
	}
}

void ALSLauncherProjectile::Multicast_PlayExplosionFX_Implementation(const FVector_NetQuantize& ExplosionLoc)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ExplosionNiagara)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, ExplosionNiagara, ExplosionLoc, FRotator::ZeroRotator, FVector(1.8f));
	}
	else if (ExplosionFX)
	{
		UGameplayStatics::SpawnEmitterAtLocation(World, ExplosionFX, ExplosionLoc, FRotator::ZeroRotator, FVector(1.5f));
	}

	if (bDrawDebugExplosionRadius)
	{
		DrawDebugSphere(World, ExplosionLoc, ExplosionRadius, 24, FColor(255, 85, 20), false, 0.25f, 0, 1.5f);
	}

	// 爆炸瞬间立即隐藏弹体本身，仅保留橙红强光闪光与粒子特效，绝不放大遮挡屏幕
	if (ProjectileMesh)
	{
		ProjectileMesh->SetVisibility(false, true);
	}
	if (ProjectileLight)
	{
		ProjectileLight->SetWorldLocation(ExplosionLoc);
		ProjectileLight->SetLightColor(FLinearColor(1.0f, 0.45f, 0.08f));
		ProjectileLight->SetIntensity(20000.0f);
		ProjectileLight->SetAttenuationRadius(850.0f);
		ProjectileLight->SetVisibility(true);
	}

	FTimerHandle BlastFlashTimer;
	World->GetTimerManager().SetTimer(
		BlastFlashTimer,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (ProjectileLight)
			{
				ProjectileLight->SetVisibility(false);
			}
		}),
		0.10f,
		false
	);

	if (ExplosionSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, ExplosionSound, ExplosionLoc, 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, ExplosionSoundAttenuation);
	}
}

void ALSLauncherProjectile::Explode()
{
	if (!HasAuthority() || bHasExploded)
	{
		return;
	}
	bHasExploded = true;
	GetWorldTimerManager().ClearTimer(FuseTimerHandle);

	const FVector ExplosionLoc = GetActorLocation();

	// 立即关闭碰撞并停住运动，保留 0.25s 寿命供 Multicast 火光与客户端同步完成
	SetActorEnableCollision(false);
	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
	}

	Multicast_PlayExplosionFX(ExplosionLoc);

	if (UWorld* World = GetWorld())
	{
		TArray<FOverlapResult> Overlaps;
		const FCollisionShape Sphere = FCollisionShape::MakeSphere(ExplosionRadius);
		FCollisionQueryParams OverlapParams;
		OverlapParams.AddIgnoredActor(this);
		if (ShooterActor)
		{
			OverlapParams.AddIgnoredActor(ShooterActor);
		}

		World->OverlapMultiByChannel(Overlaps, ExplosionLoc, FQuat::Identity, ECC_Pawn, Sphere, OverlapParams);

		// 构建统一防穿墙射线忽略表：所有角色身体（包括前面吃满伤害的人与发射者自身）都不能当成实体墙挡住爆炸冲击波
		FCollisionQueryParams BaseLosParams;
		BaseLosParams.AddIgnoredActor(this);
		if (ShooterActor)
		{
			BaseLosParams.AddIgnoredActor(ShooterActor);
			TArray<AActor*> ShooterAttached;
			ShooterActor->GetAttachedActors(ShooterAttached);
			BaseLosParams.AddIgnoredActors(ShooterAttached);
		}
		for (const FOverlapResult& OverlapActorItem : Overlaps)
		{
			if (AActor* OverlapActor = OverlapActorItem.GetActor())
			{
				BaseLosParams.AddIgnoredActor(OverlapActor);
			}
		}

		const FVector TraceOrigin = ExplosionLoc + FVector(0.0f, 0.0f, 8.0f);
		TSet<AActor*> DamagedActors;
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Victim = Overlap.GetActor();
			if (!Victim || DamagedActors.Contains(Victim))
			{
				continue;
			}

			// 过滤无生命组件或已死亡的目标，避免误炸地面残骸或触发无效跳字
			ULSHealthComponent* VictimHealthComp = Victim->FindComponentByClass<ULSHealthComponent>();
			if (!VictimHealthComp || VictimHealthComp->IsDead())
			{
				continue;
			}

			// 视线防穿墙遮挡检测 (仅检测静态墙体/掩体遮挡，不计算其他敌人遮挡)
			FHitResult HitCheck;
			const FVector VictimCenter = Victim->GetActorLocation() + FVector(0.0f, 0.0f, 40.0f);
			const bool bBlocked = World->LineTraceSingleByChannel(HitCheck, TraceOrigin, VictimCenter, ECC_Visibility, BaseLosParams);
			if (bBlocked)
			{
				continue;
			}

			DamagedActors.Add(Victim);

			// 径向线性伤害衰减（边缘保底 35% 伤害）
			const float Dist = FVector::Dist(ExplosionLoc, VictimCenter);
			const float DamagePercent = FMath::Clamp(1.0f - (Dist / FMath::Max(1.0f, ExplosionRadius)), 0.35f, 1.0f);
			const float StartingDamage = ExplosionDamage * DamagePercent;

			// 先读取受击者当前主导底元素（如冰步枪刚挂上的冰），再走通用伤害计算器吃满 2.0x 融化等增幅倍率
			ULSElementComponent* TargetElemComp = Victim->FindComponentByClass<ULSElementComponent>();
			const FGameplayTag AuraTag = TargetElemComp ? TargetElemComp->GetPrimaryAuraTag() : FGameplayTag();

			FLSDamageContext DamageContext;
			DamageContext.DamageCauser = ShooterActor;
			DamageContext.TargetActor = Victim;
			DamageContext.BaseDamage = StartingDamage;
			DamageContext.FinalDamage = StartingDamage;
			DamageContext.ElementTag = ElementTag;
			DamageContext.DamageTypeTag = LSTags::TAG_Damage_Type_Explosion;
			DamageContext.HitResult.ImpactPoint = VictimCenter;

			FLSAttackerStats AttackerStats;
			AttackerStats.Attack = StartingDamage;
			AttackerStats.CritRate = 0.05f;
			AttackerStats.CritDamage = 0.5f;
			AttackerStats.ElementalMastery = 100.0f;
			AttackerStats.Level = 90;

			FLSDefenderStats DefenderStats;
			DefenderStats.Level = 90;
			DefenderStats.Defense = 100.0f;
			DefenderStats.ElementalResistance = 0.0f;

			ULSDamageCalculator::CalculateDamage(DamageContext, AttackerStats, DefenderStats, AuraTag);

			// 结算元素附着消耗与反应广播（默认绕过 ICD，保证切枪火榴弹稳定触发融化）
			if (TargetElemComp && ElementTag.IsValid())
			{
				TargetElemComp->ApplyElement(ShooterActor ? ShooterActor : this, ElementTag, ElementGauge, bBypassElementICD);
			}

			// 扣除生命
			Victim->TakeDamage(DamageContext.FinalDamage, FDamageEvent(), ShooterActor ? ShooterActor->GetInstigatorController() : nullptr, ShooterActor ? ShooterActor : this);

			// 全局总线广播（触发 HUD HitMarker、命中声效与 3D 融化大数字跳字）
			if (ULSEventBus* EventBus = ULSEventBus::Get(this))
			{
				EventBus->OnDamageDealt.Broadcast(DamageContext);
			}
		}
	}

	SetLifeSpan(0.25f);
}