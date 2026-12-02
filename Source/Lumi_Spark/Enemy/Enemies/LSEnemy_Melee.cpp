#include "LSEnemy_Melee.h"
#include "Character/LSCharacterBase.h"
#include "Core/LSDebugHelpers.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraShakeBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/DamageEvents.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

ALSEnemy_Melee::ALSEnemy_Melee()
{
	ActiveGameplayTags.AddTag(LSTags::TAG_Enemy_Type_Melee);
	DefaultCombatRunSpeed = 500.0f;
}

bool ALSEnemy_Melee::CanAttackTarget(const AActor* Target) const
{
	if (bIsDead || IsAttackInProgress() || bIsOnAttackCooldown || !Target)
	{
		return false;
	}

	// 破盾瘫痪/硬直标签下禁止出招
	if (Tags.Contains(TEXT("State.Stunned")) || ActiveGameplayTags.HasTag(LSTags::TAG_State_Stunned))
	{
		return false;
	}

	if (const ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(Target))
	{
		if (LSChar->IsDead() || LSChar->IsDowned() || LSChar->IsExtracted())
		{
			return false;
		}
	}

	const FVector MyLoc = GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	if (FMath::Abs(TargetLoc.Z - MyLoc.Z) > MeleeMaxHeightDiff)
	{
		return false;
	}

	return FVector::DistSquared2D(MyLoc, TargetLoc) <= FMath::Square(MeleeAttackRange);
}

bool ALSEnemy_Melee::TryStartAttack(AActor* Target)
{
	if (!CanAttackTarget(Target))
	{
		return false;
	}

	StartChargeAttack(Target);
	return bIsWindingUp;
}

void ALSEnemy_Melee::StartChargeAttack(AActor* Target)
{
	if (!HasAuthority() || !CanAttackTarget(Target))
	{
		return;
	}

	bIsWindingUp = true;
	AttackTarget = Target;

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}
	FaceTargetYaw(Target);

	Multicast_PlayWindupFX();
	OnMeleeWindupStarted(Target);

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			WindupTimerHandle,
			this,
			&ALSEnemy_Melee::HandleWindupFinished,
			FMath::Max(0.05f, ChargeWindupDuration),
			false
		);
	}
}

float ALSEnemy_Melee::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const float FinalDmg = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

	// 蓄力前摇期间受到足额单发伤害，直接打断破招
	if (!bIsDead && bIsWindingUp && FinalDmg >= InterruptDamageThreshold)
	{
		InterruptAttack();
	}

	return FinalDmg;
}

void ALSEnemy_Melee::InterruptAttack()
{
	if (!HasAuthority() || (!bIsWindingUp && !bIsLungingStrike))
	{
		return;
	}

	bIsWindingUp = false;
	bIsLungingStrike = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WindupTimerHandle);
		World->GetTimerManager().ClearTimer(StrikeTimerHandle);
	}

	Multicast_EndWindupFX(true);

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	// 打断后进入可控踉跄硬直窗口，并启动攻击冷却
	bIsStaggered = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			StaggerTimerHandle,
			this,
			&ALSEnemy_Melee::FinishStagger,
			FMath::Max(0.1f, StaggerDuration),
			false
		);
	}
	StartAttackCooldown();

	OnAttackInterrupted.Broadcast();
	LS_SCREEN_DEBUG(2030, 1.5f, FColor::Cyan, FString::Printf(TEXT("⚡ [破招] %s 近战蓄力被打断！"), *GetName()));
}

void ALSEnemy_Melee::HandleWindupFinished()
{
	bIsWindingUp = false;
	Multicast_EndWindupFX(false);

	if (!HasAuthority() || bIsDead || !AttackTarget.IsValid())
	{
		Multicast_EndAttackRecoveryFX();
		StartAttackCooldown();
		return;
	}

	if (Tags.Contains(TEXT("State.Stunned")) || ActiveGameplayTags.HasTag(LSTags::TAG_State_Stunned))
	{
		Multicast_EndAttackRecoveryFX();
		StartAttackCooldown();
		return;
	}

	AActor* Target = AttackTarget.Get();
	FaceTargetYaw(Target);
	Multicast_PlayStrikeSwingFX();

	const bool bShouldLunge = (!MeleeAttackMontage || !bLungeOnlyWithoutMontage) && (LungeForwardSpeed > 0.0f);
	if (bShouldLunge)
	{
		bIsLungingStrike = true;

		FVector Dir2D = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (Dir2D.IsNearlyZero())
		{
			Dir2D = GetActorForwardVector().GetSafeNormal2D();
		}

		if (const UCharacterMovementComponent* MoveComp = GetCharacterMovement())
		{
			if (MoveComp->IsMovingOnGround())
			{
				const FVector LungeVelocity = Dir2D * LungeForwardSpeed + FVector(0.0f, 0.0f, LungeUpwardBoost);
				LaunchCharacter(LungeVelocity, true, true);
			}
		}

		if (LungeHitDelay > KINDA_SMALL_NUMBER)
		{
			if (UWorld* World = GetWorld())
			{
				World->GetTimerManager().SetTimer(
					StrikeTimerHandle,
					this,
					&ALSEnemy_Melee::ExecuteMeleeStrike,
					LungeHitDelay,
					false
				);
				return;
			}
		}
	}

	ExecuteMeleeStrike();
}

void ALSEnemy_Melee::ExecuteMeleeStrike()
{
	bIsLungingStrike = false;
	StartAttackCooldown();
	StartAttackRecovery();

	if (!HasAuthority() || bIsDead || !AttackTarget.IsValid())
	{
		return;
	}

	AActor* Target = AttackTarget.Get();
	if (const ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(Target))
	{
		if (LSChar->IsDead() || LSChar->IsDowned() || LSChar->IsExtracted())
		{
			OnMeleeStrikeExecuted(Target, false);
			return;
		}
	}

	const FVector MyLoc = GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const float HeightDiff = FMath::Abs(TargetLoc.Z - MyLoc.Z);
	const float Dist2D = FVector::Dist2D(MyLoc, TargetLoc);

	FVector ToTarget2D = (TargetLoc - MyLoc).GetSafeNormal2D();
	const FVector Forward2D = GetActorForwardVector().GetSafeNormal2D();
	const float ForwardDot = ToTarget2D.IsNearlyZero() ? 1.0f : FVector::DotProduct(Forward2D, ToTarget2D);

	const bool bInStrikeZone = (Dist2D <= MeleeStrikeRange) && (HeightDiff <= MeleeMaxHeightDiff) && (ForwardDot >= MeleeStrikeMinForwardDot);
	if (!bInStrikeZone)
	{
		OnMeleeStrikeExecuted(Target, false);
		return;
	}

	FHitResult HitInfo;
	HitInfo.ImpactPoint = TargetLoc;
	HitInfo.ImpactNormal = -ToTarget2D;
	const FVector StrikeDir = (TargetLoc - MyLoc).GetSafeNormal();
	FPointDamageEvent PointDmg(MeleeDamage, HitInfo, StrikeDir, nullptr);

	const float DealtDamage = Target->TakeDamage(MeleeDamage, PointDmg, GetController(), this);
	const bool bDidHit = (DealtDamage > 0.0f);

	if (bDidHit)
	{
		Multicast_PlayHitImpactFX(TargetLoc);

		// 命中未处于霸体的目标角色时附加轻微击退与受击震屏
		if (ACharacter* TargetChar = Cast<ACharacter>(Target))
		{
			const ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(TargetChar);
			if (StrikeKnockbackStrength > 0.0f && (!LSChar || !LSChar->HasSuperArmor()))
			{
				const FVector KnockDir = (ToTarget2D.IsNearlyZero() ? Forward2D : ToTarget2D);
				TargetChar->LaunchCharacter(KnockDir * StrikeKnockbackStrength + FVector(0.0f, 0.0f, 80.0f), true, false);
			}

			if (StrikeCameraShakeClass)
			{
				if (APlayerController* TargetPC = Cast<APlayerController>(TargetChar->GetController()))
				{
					TargetPC->ClientStartCameraShake(StrikeCameraShakeClass);
				}
			}
		}

		OnMeleeAttackHit.Broadcast(Target, DealtDamage);
		LS_SCREEN_DEBUG(2031, 1.5f, FColor::Red,
			FString::Printf(TEXT("👊 [近战命中] %s 对玩家造成 %.0f 伤害！"), *GetName(), DealtDamage));
	}

	OnMeleeStrikeExecuted(Target, bDidHit);
}

void ALSEnemy_Melee::StartAttackRecovery()
{
	if (!HasAuthority() || bIsDead || AttackRecoveryDuration <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		MoveComp->StopMovementImmediately();
	}

	bIsRecovering = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			RecoveryTimerHandle,
			this,
			&ALSEnemy_Melee::FinishAttackRecovery,
			AttackRecoveryDuration,
			false
		);
	}
}

void ALSEnemy_Melee::FinishAttackRecovery()
{
	bIsRecovering = false;
	Multicast_EndAttackRecoveryFX();
}

void ALSEnemy_Melee::StartAttackCooldown()
{
	bIsOnAttackCooldown = true;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			CooldownTimerHandle,
			this,
			&ALSEnemy_Melee::FinishAttackCooldown,
			FMath::Max(0.1f, AttackCooldown),
			false
		);
	}
}

void ALSEnemy_Melee::FinishAttackCooldown()
{
	bIsOnAttackCooldown = false;
}

void ALSEnemy_Melee::FinishStagger()
{
	bIsStaggered = false;
}

void ALSEnemy_Melee::FaceTargetYaw(const AActor* Target)
{
	if (!Target)
	{
		return;
	}

	const FVector Delta = Target->GetActorLocation() - GetActorLocation();
	if (Delta.SizeSquared2D() > KINDA_SMALL_NUMBER)
	{
		FRotator NewRot = GetActorRotation();
		NewRot.Yaw = Delta.Rotation().Yaw;
		SetActorRotation(NewRot);
	}
}

void ALSEnemy_Melee::ClearAllMeleeTimers()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& TM = World->GetTimerManager();
		TM.ClearTimer(WindupTimerHandle);
		TM.ClearTimer(StrikeTimerHandle);
		TM.ClearTimer(RecoveryTimerHandle);
		TM.ClearTimer(CooldownTimerHandle);
		TM.ClearTimer(StaggerTimerHandle);
	}
	bIsWindingUp = false;
	bIsLungingStrike = false;
	bIsRecovering = false;
	bIsStaggered = false;
	bIsOnAttackCooldown = false;
}

void ALSEnemy_Melee::OnDeath(AActor* Killer)
{
	ClearAllMeleeTimers();
	ClearTelegraphTint();
	Super::OnDeath(Killer);
}

void ALSEnemy_Melee::Multicast_PlayWindupFX_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || bIsDead)
	{
		return;
	}

	if (WindupSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, WindupSound, GetActorLocation(), 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, EnemySoundAttenuation);
	}

	if (MeleeAttackMontage)
	{
		PlayAnimMontage(MeleeAttackMontage, MeleeAttackMontagePlayRate);
	}

	if (bEnableWindupColorTelegraph)
	{
		ApplyTelegraphTint(WindupTelegraphColor, WindupTelegraphAlpha);
	}
}

void ALSEnemy_Melee::Multicast_EndWindupFX_Implementation(bool bWasInterrupted)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	ClearTelegraphTint();

	if (bWasInterrupted)
	{
		if (MeleeAttackMontage)
		{
			StopAnimMontage(MeleeAttackMontage);
		}
		if (MeleeInterruptMontage && !bIsDead)
		{
			PlayAnimMontage(MeleeInterruptMontage);
		}
	}
}

void ALSEnemy_Melee::Multicast_PlayStrikeSwingFX_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || bIsDead)
	{
		return;
	}

	if (AttackSwingSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, AttackSwingSound, GetActorLocation(), 1.0f, FMath::FRandRange(0.94f, 1.06f), 0.0f, EnemySoundAttenuation);
	}
}

void ALSEnemy_Melee::Multicast_PlayHitImpactFX_Implementation(const FVector_NetQuantize& ImpactLocation)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (AttackHitSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, AttackHitSound, FVector(ImpactLocation), 1.0f, FMath::FRandRange(0.95f, 1.05f), 0.0f, EnemySoundAttenuation);
	}
}

void ALSEnemy_Melee::Multicast_EndAttackRecoveryFX_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || bIsDead || !bBlendOutAttackMontageOnRecoveryEnd || !MeleeAttackMontage)
	{
		return;
	}

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UAnimInstance* AnimInst = MeshComp->GetAnimInstance())
		{
			if (AnimInst->Montage_IsPlaying(MeleeAttackMontage))
			{
				AnimInst->Montage_Stop(FMath::Max(0.05f, AttackMontageBlendOutTime), MeleeAttackMontage);
			}
		}
	}
}