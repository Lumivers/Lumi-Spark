#include "LSLauncher.h"
#include "LSLauncherProjectile.h"
#include "Weapon/LSRecoilComponent.h"
#include "Character/LSCharacterBase.h"
#include "Character/LSCameraComponent.h"
#include "Core/LSTypes.h"
#include "Core/LSDebugHelpers.h"
#include "Engine/World.h"

ALSLauncher::ALSLauncher()
{
	WeaponDisplayName = FText::FromString(TEXT("榴弹发射器"));
	WeaponTypeTag = LSTags::TAG_Weapon_Type_Launcher;
	CrosshairStyle = ELSCrosshairStyle::LauncherBracket;
	ElementTag = LSTags::TAG_Element_Pyro;
	ElementGauge = ELSElementGauge::Heavy; // 标配 2U 强火，轰中挂冰敌人直接引爆 2.0x 融化！

	FireMode = ELSFireMode::SemiAuto;
	FireRate = 75.0f;                   // 75 RPM 单发重型榴弹
	BaseDamage = 200.0f;                // 200 点范围高爆基础伤（融化可直接 400+）
	MagazineSize = 6;
	CurrentAmmo = 6;
	MaxReserveAmmo = 36;
	CurrentReserveAmmo = 36;
	ReloadTime = 2.4f;

	MaxRange = 8000.0f;
	BaseSpread = 0.8f;
	MaxSpread = 3.0f;
	SpreadIncreasePerShot = 0.8f;
	SpreadRecoveryRate = 6.0f;
	ADSSpreadMultiplier = 0.5f;

	// 强化单发重炮后坐力回冲 + 更快回弹复位
	RecoilKickDistance = 3.5f;
	RecoilKickPitch = 3.6f;
	RecoilKickYaw = 0.9f;
	RecoilRecoverySpeed = 22.0f;
	MaxRecoilKickDistance = 5.0f;
	ADSRecoilKickMultiplier = 0.6f;

	if (RecoilComponent)
	{
		const TArray<FVector2D> LauncherPattern = {
			FVector2D( 0.05f, 3.20f),
			FVector2D(-0.07f, 3.00f),
			FVector2D( 0.08f, 3.20f),
			FVector2D(-0.06f, 3.00f)
		};
		RecoilComponent->ConfigureRecoilDefaults(LauncherPattern, 1.0f, 12.0f, 0.72f, 11.5f, true, 0.10f, 3, 0.10f, 2.80f);
	}

	// 默认指定为我们自带的发光火榴弹实体类
	ProjectileClass = ALSLauncherProjectile::StaticClass();
}

void ALSLauncher::FireOnce()
{
	if (!CanFire())
	{
		StopFire();
		if (CurrentAmmo <= 0 && CanReload())
		{
			LS_SCREEN_DEBUG(-1, 1.0f, FColor::Orange, TEXT("⚠️ 弹药打光，自动触发换弹！"));
			Reload();
		}
		return;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar)
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		LastFireTime = World->GetTimeSeconds();
	}

	bool bIsADS = false;
	if (ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(OwnerChar))
	{
		if (ULSCameraComponent* Cam = LSChar->GetCameraComponent())
		{
			bIsADS = Cam->IsADS();
		}
	}

	// 复用基类双段视差收敛计算枪口起点与准星汇聚落点
	FVector MuzzleLocation = FVector::ZeroVector;
	FVector TraceEnd = FVector::ZeroVector;
	if (!CalculateTraceEndpoints(MuzzleLocation, TraceEnd, bIsADS))
	{
		return;
	}

	FRotator LaunchRotation = (TraceEnd - MuzzleLocation).GetSafeNormal().Rotation();
	LaunchRotation.Pitch += LaunchPitchCompensation;

	// 本地先行播放开火音效、枪口火光与重炮后坐力
	PlayLocalFireEffects(bIsADS);

	// 客户端本地先行预测扣弹（无限弹药模式下不扣）
	if (!HasAuthority() && !bInfiniteAmmo)
	{
		CurrentAmmo = FMath::Max(0, CurrentAmmo - 1);
		OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize, CurrentReserveAmmo);
	}

	// 由服务端权威扣弹并生成物理榴弹
	Server_LaunchProjectile(MuzzleLocation, LaunchRotation);

	// 若最后一发榴弹打空且存在备弹，立即自动换弹
	TryAutoReloadWhenEmpty();
}

bool ALSLauncher::Server_LaunchProjectile_Validate(const FVector_NetQuantize& MuzzleLoc, const FRotator& LaunchRot)
{
	return true;
}

void ALSLauncher::Server_LaunchProjectile_Implementation(const FVector_NetQuantize& MuzzleLoc, const FRotator& LaunchRot)
{
	if (!CanFire())
	{
		return;
	}

	if (!bInfiniteAmmo)
	{
		CurrentAmmo = FMath::Max(0, CurrentAmmo - 1);
	}
	OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize, CurrentReserveAmmo);

	const FVector ForwardEnd = MuzzleLoc + LaunchRot.Vector() * 1000.0f;
	Multicast_FireEffects(MuzzleLoc, ForwardEnd);

	AActor* OwnerActor = GetOwner();
	if (ProjectileClass && GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = OwnerActor;
		SpawnParams.Instigator = Cast<APawn>(OwnerActor);
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (ALSLauncherProjectile* Proj = GetWorld()->SpawnActor<ALSLauncherProjectile>(ProjectileClass, MuzzleLoc, LaunchRot, SpawnParams))
		{
			Proj->InitializeProjectile(BaseDamage, ElementTag, ElementGauge, OwnerActor, ExplosionNiagara, ExplosionSound);
		}
	}
}