#include "LSElementalField.h"
#include "Character/LSCharacterBase.h"
#include "Components/SphereComponent.h"
#include "Core/LSEventBus.h"
#include "DrawDebugHelpers.h"
#include "Element/LSElementComponent.h"
#include "Enemy/LSEnemyBase.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

ALSElementalField::ALSElementalField()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	FieldSphere = CreateDefaultSubobject<USphereComponent>(TEXT("FieldSphere"));
	FieldSphere->InitSphereRadius(FieldRadius);
	FieldSphere->SetCollisionProfileName(TEXT("Trigger"));
	FieldSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	FieldSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	RootComponent = FieldSphere;

	// 默认加载风旋逆向水波 Niagara 特效，确保打包 Cooker 自动收录该特效及依赖材质
	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> AnemoVortexFinder(
		TEXT("/Game/Effects/Particles/Grenades/NS_AnemoVortex.NS_AnemoVortex"));
	if (AnemoVortexFinder.Succeeded())
	{
		AnemoFieldNiagaraSystem = AnemoVortexFinder.Object;
	}
}

void ALSElementalField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ALSElementalField, Duration);
	DOREPLIFETIME(ALSElementalField, FieldRadius);
	DOREPLIFETIME(ALSElementalField, ElementTag);
}

void ALSElementalField::BeginPlay()
{
	Super::BeginPlay();

	SetLifeSpan(Duration);
	ConfigureFieldState();

	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(PeriodicTimerHandle, this, &ALSElementalField::HandlePeriodicTick, TickInterval, true);
	}
}

void ALSElementalField::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(PeriodicTimerHandle);
		World->GetTimerManager().ClearTimer(AnemoPullTimerHandle);
	}
	if (ActiveFieldNiagaraComp)
	{
		ActiveFieldNiagaraComp->Deactivate();
		ActiveFieldNiagaraComp = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void ALSElementalField::InitializeField(FGameplayTag InElementTag, AActor* InInstigator, float InDuration, float InRadius)
{
	ElementTag = InElementTag;
	FieldInstigator = InInstigator;
	Duration = FMath::Max(0.2f, InDuration);
	FieldRadius = FMath::Max(50.0f, InRadius);

	ConfigureFieldState();
}

void ALSElementalField::OnRep_FieldConfig()
{
	ConfigureFieldState();
}

void ALSElementalField::ConfigureFieldState()
{
	if (FieldSphere)
	{
		FieldSphere->SetSphereRadius(FieldRadius);
	}
	SetLifeSpan(Duration);

	if (ElementTag == LSTags::TAG_Element_Anemo)
	{
		if (HasAuthority() && !GetWorldTimerManager().IsTimerActive(AnemoPullTimerHandle))
		{
			GetWorldTimerManager().SetTimer(AnemoPullTimerHandle, this, &ALSElementalField::HandleAnemoPullTick, AnemoPullInterval, true, 0.02f);
		}
	}
	else if (HasAuthority())
	{
		GetWorldTimerManager().ClearTimer(AnemoPullTimerHandle);
	}

	SpawnFieldNiagaraIfConfigured();
}

UNiagaraSystem* ALSElementalField::GetEffectiveFieldNiagaraSystem() const
{
	if (FieldNiagaraSystem)
	{
		return FieldNiagaraSystem.Get();
	}

	if (ElementTag == LSTags::TAG_Element_Anemo)
	{
		return AnemoFieldNiagaraSystem.Get();
	}

	return nullptr;
}

void ALSElementalField::SpawnFieldNiagaraIfConfigured()
{
	UNiagaraSystem* NiagaraAsset = GetEffectiveFieldNiagaraSystem();
	if (GetNetMode() == NM_DedicatedServer || ActiveFieldNiagaraComp || !NiagaraAsset || !FieldSphere)
	{
		return;
	}

	ActiveFieldNiagaraComp = UNiagaraFunctionLibrary::SpawnSystemAttached(
		NiagaraAsset,
		FieldSphere,
		NAME_None,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		EAttachLocation::KeepRelativeOffset,
		true);

	// 默认风旋资产按 480cm 基准半径制作，运行期按实际 FieldRadius 等比对齐地面圆盘
	if (ActiveFieldNiagaraComp && ElementTag == LSTags::TAG_Element_Anemo && !FieldNiagaraSystem)
	{
		const float RadiusScale = FMath::Max(0.25f, FieldRadius / 480.0f);
		ActiveFieldNiagaraComp->SetRelativeScale3D(FVector(RadiusScale, RadiusScale, 1.0f));
	}
}

void ALSElementalField::HandleAnemoPullTick()
{
	if (!HasAuthority() || !FieldSphere || ElementTag != LSTags::TAG_Element_Anemo)
	{
		return;
	}

	TArray<AActor*> OverlappingActors;
	FieldSphere->GetOverlappingActors(OverlappingActors, APawn::StaticClass());

	const FVector Center = GetActorLocation();
	const bool bInstigatorIsEnemy = FieldInstigator && FieldInstigator->IsA(ALSEnemyBase::StaticClass());

	for (AActor* Victim : OverlappingActors)
	{
		if (!Victim || Victim == FieldInstigator)
		{
			continue;
		}

		// 非敌方释放的元素场（含玩家自身及 FieldInstigator 缺省情况）不拉扯己方玩家角色
		if (!bInstigatorIsEnemy)
		{
			const APawn* VictimPawn = Cast<APawn>(Victim);
			if (Victim->IsA(ALSCharacterBase::StaticClass()) || (VictimPawn && VictimPawn->IsPlayerControlled()))
			{
				continue;
			}
		}

		ACharacter* VictimChar = Cast<ACharacter>(Victim);
		if (!VictimChar)
		{
			continue;
		}

		float PullScale = 1.0f;
		if (ALSEnemyBase* EnemyVictim = Cast<ALSEnemyBase>(Victim))
		{
			if (EnemyVictim->IsDead())
			{
				continue;
			}
			// 压制敌人自主移动速度，避免 AI 直线挣脱风旋
			EnemyVictim->ApplyFieldSlow(AnemoEnemySlowMultiplier, AnemoPullInterval + 0.14f);
			if (EnemyVictim->HasSuperArmor())
			{
				PullScale = AnemoSuperArmorPullScale;
			}
		}

		if (PullScale <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const FVector VictimLoc = VictimChar->GetActorLocation();
		const FVector ToCenter2D(Center.X - VictimLoc.X, Center.Y - VictimLoc.Y, 0.0f);
		const float Dist2D = ToCenter2D.Size();

		const FVector RadialDir = (Dist2D > 1.0f) ? (ToCenter2D / Dist2D) : FVector::ZeroVector;
		const FVector TangentDir = RadialDir.IsNearlyZero() ? FVector::ZeroVector : FVector(-RadialDir.Y, RadialDir.X, 0.0f);

		FVector PullVelocity = FVector::ZeroVector;
		if (Dist2D > AnemoCoreDeadZoneRadius)
		{
			const float DistRatio = FMath::Clamp(Dist2D / FMath::Max(1.0f, FieldRadius), 0.35f, 1.0f);
			const FVector CombinedDir = (RadialDir + TangentDir * AnemoSwirlTangentRatio).GetSafeNormal();
			PullVelocity = CombinedDir * (AnemoPullSpeed * PullScale * FMath::Lerp(0.75f, 1.15f, DistRatio));

			if (const UCharacterMovementComponent* MoveComp = VictimChar->GetCharacterMovement())
			{
				if (MoveComp->IsMovingOnGround())
				{
					PullVelocity.Z = AnemoGroundLiftSpeed * PullScale;
				}
			}
		}
		else if (!TangentDir.IsNearlyZero())
		{
			// 聚到风眼核心后轻度环绕稳住位置
			PullVelocity = (TangentDir * 0.8f + RadialDir * 0.25f) * (AnemoPullSpeed * 0.28f * PullScale);
		}

		VictimChar->LaunchCharacter(PullVelocity, true, false);
	}
}

void ALSElementalField::ApplyFieldTickDamageAndElement(AActor* Victim, float DamageAmount)
{
	if (!Victim)
	{
		return;
	}

	if (ULSElementComponent* TargetElemComp = Victim->FindComponentByClass<ULSElementComponent>())
	{
		TargetElemComp->ApplyElement(FieldInstigator ? FieldInstigator : this, ElementTag, ELSElementGauge::Light);
	}

	if (DamageAmount <= 0.0f)
	{
		return;
	}

	Victim->TakeDamage(DamageAmount, FDamageEvent(), FieldInstigator ? FieldInstigator->GetInstigatorController() : nullptr, this);

	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		FLSDamageContext Context;
		Context.DamageCauser = FieldInstigator ? FieldInstigator : this;
		Context.TargetActor = Victim;
		Context.BaseDamage = DamageAmount;
		Context.FinalDamage = DamageAmount;
		Context.ElementTag = ElementTag;
		Context.DamageTypeTag = LSTags::TAG_Damage_Type_DoT;
		EventBus->OnDamageDealt.Broadcast(Context);
	}
}

void ALSElementalField::HandlePeriodicTick()
{
	if (!HasAuthority() || !FieldSphere) return;

	TArray<AActor*> OverlappingActors;
	FieldSphere->GetOverlappingActors(OverlappingActors, APawn::StaticClass());

	// 尚未配置自定义 Niagara 粒子时，保留简洁地面范围提示圈
	if (!GetEffectiveFieldNiagaraSystem())
	{
		DrawDebugCircle(GetWorld(), GetActorLocation(), FieldRadius, 32, GetFieldDebugColor(), false, TickInterval + 0.05f, 0, 2.5f, FVector(0, 0, 1), FVector(1, 0, 0));
	}

	const bool bInstigatorIsEnemy = FieldInstigator && FieldInstigator->IsA(ALSEnemyBase::StaticClass());

	for (AActor* Victim : OverlappingActors)
	{
		// 忽略自身与手雷投掷者；非敌方领域同时忽略所有己方玩家角色
		if (!Victim || Victim == FieldInstigator) continue;
		if (!bInstigatorIsEnemy)
		{
			const APawn* VictimPawn = Cast<APawn>(Victim);
			if (Victim->IsA(ALSCharacterBase::StaticClass()) || (VictimPawn && VictimPawn->IsPlayerControlled()))
			{
				continue;
			}
		}

		// 1. 火海领域：持续 DoT 伤害与 1U 弱火附着
		if (ElementTag == LSTags::TAG_Element_Pyro)
		{
			ApplyFieldTickDamageAndElement(Victim, FireDoTDamage);
		}
		// 2. 水雾 / 雷磁领域：周期性施加 1U 弱元素附着
		else if (ElementTag == LSTags::TAG_Element_Hydro || ElementTag == LSTags::TAG_Element_Electro)
		{
			ApplyFieldTickDamageAndElement(Victim, 0.0f);
		}
		// 3. 霜原领域：持续 1U 弱冰附着，且降低 40% 移动速度
		else if (ElementTag == LSTags::TAG_Element_Cryo)
		{
			ApplyFieldTickDamageAndElement(Victim, 0.0f);

			if (ALSEnemyBase* EnemyVictim = Cast<ALSEnemyBase>(Victim))
			{
				EnemyVictim->ApplyFieldSlow(IceSlowMultiplier, TickInterval + 0.15f);
			}
			else if (ACharacter* VictimChar = Cast<ACharacter>(Victim))
			{
				if (UCharacterMovementComponent* MoveComp = VictimChar->GetCharacterMovement())
				{
					MoveComp->MaxWalkSpeed = FMath::Max(150.0f, MoveComp->MaxWalkSpeed * IceSlowMultiplier);
				}
			}
		}
		// 4. 风旋领域：周期施加 1U 弱风（触发扩散）并附带轻微风切伤害
		else if (ElementTag == LSTags::TAG_Element_Anemo)
		{
			ApplyFieldTickDamageAndElement(Victim, AnemoVortexTickDamage);
		}
	}
}

FColor ALSElementalField::GetFieldDebugColor() const
{
	if (ElementTag == LSTags::TAG_Element_Pyro) return FColor::Red;
	if (ElementTag == LSTags::TAG_Element_Hydro) return FColor::Blue;
	if (ElementTag == LSTags::TAG_Element_Cryo) return FColor::Cyan;
	if (ElementTag == LSTags::TAG_Element_Electro) return FColor::Purple;
	if (ElementTag == LSTags::TAG_Element_Anemo) return FColor::Emerald;
	return FColor::Yellow;
}
