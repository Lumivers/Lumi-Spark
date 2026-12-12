#include "LSShotgun.h"
#include "Weapon/LSRecoilComponent.h"
#include "Character/LSCharacterBase.h"
#include "Character/LSCameraComponent.h"
#include "Core/LSTypes.h"
#include "Kismet/GameplayStatics.h"

ALSShotgun::ALSShotgun()
{
	WeaponDisplayName = FText::FromString(TEXT("寒霜重型霰弹枪"));
	WeaponTypeTag = LSTags::TAG_Weapon_Type_Shotgun;
	CrosshairStyle = ELSCrosshairStyle::ShotgunCircle;
	ElementTag = LSTags::TAG_Element_Cryo;
	ElementGauge = ELSElementGauge::Heavy; // 2U 强冰，命中带火敌人引爆 2.0x 融化暴击

	FireMode = ELSFireMode::SemiAuto;
	FireRate = 100.0f;                  // 100 RPM 泵动/半自动节拍
	BaseDamage = 16.0f;                 // 16 伤/弹丸 × 8 = 128 点基础总伤！
	HeadshotMultiplier = 1.5f;
	MagazineSize = 8;
	CurrentAmmo = 8;
	MaxReserveAmmo = 48;
	CurrentReserveAmmo = 48;
	ReloadTime = 2.4f;

	// 射程与极速衰减（超过 15 米伤害剧烈衰退）
	MaxRange = 2500.0f;
	DamageDropoffStart = 400.0f;
	DamageDropoffEnd = 1500.0f;
	MinDamageMultiplier = 0.2f;

	// 宽散布面
	BaseSpread = 4.2f;
	MaxSpread = 7.0f;
	SpreadIncreasePerShot = 1.0f;
	SpreadRecoveryRate = 4.0f;
	ADSSpreadMultiplier = 0.65f;

	// 霰弹枪战术飞行弹道参数（450 m/s 弹丸初速，1.2 米紧凑尾迹，多弹丸并发扇形散布）
	BulletTracerSpeed = 450.0f;
	TracerRibbonLength = 1.2f;
	bUseDirectTraceEndTiming = true;

	// 重型霰弹枪枪身程序化后坐力回冲（沉重单发后挫与枪口上跳，与脊椎抖动同频）
	RecoilKickDistance = 2.6f;
	RecoilKickPitch = 2.5f;
	RecoilKickYaw = 0.75f;
	RecoilRecoverySpeed = 14.0f;
	MaxRecoilKickDistance = 4.2f;
	ADSRecoilKickMultiplier = 0.6f;

	// 霰弹枪专用镜头后坐力：保留重型垂直上抬冲击，收敛过大的随机横摆以免准星偏离目标过多
	if (RecoilComponent)
	{
		const TArray<FVector2D> ShotgunPattern = {
			FVector2D( 0.06f, 2.10f),
			FVector2D(-0.08f, 1.90f),
			FVector2D( 0.10f, 1.80f),
			FVector2D(-0.07f, 1.70f)
		};
		RecoilComponent->ConfigureRecoilDefaults(ShotgunPattern, 1.0f, 10.0f, 0.65f, 6.5f, true, 0.10f, 3, 0.10f, 1.60f);
	}
}

void ALSShotgun::FireOnce()
{
	if (!CanFire())
	{
		StopFire();
		if (CurrentAmmo <= 0 && CanReload())
		{
			Reload();
		}
		return;
	}

	ACharacter* OwnerChar = Cast<ACharacter>(GetOwner());
	if (!OwnerChar) return;

	if (UWorld* World = GetWorld())
	{
		LastFireTime = World->GetTimeSeconds();
	}

	// 1. 枪口起点（走基类通用查找，兼容蓝图组件与包围盒前端估算）与视口朝向
	const FVector MuzzleLocation = GetMuzzleLocation();

	FVector CameraLocation;
	FRotator CameraRotation;
	if (APlayerController* PC = Cast<APlayerController>(OwnerChar->GetController()))
	{
		PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
	}
	else
	{
		CameraLocation = OwnerChar->GetActorLocation() + FVector(0, 0, 60.0f);
		CameraRotation = OwnerChar->GetActorRotation();
	}

	bool bIsADS = false;
	if (ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(OwnerChar))
	{
		if (ULSCameraComponent* Cam = LSChar->GetCameraComponent())
		{
			bIsADS = Cam->IsADS();
		}
	}

	const float SpreadAngle = GetFinalSpreadAngle(bIsADS);
	const FVector AimDir = CameraRotation.Vector();

	// 2. 权威端扣除 1 发大口径弹药（无限弹药模式下不扣）
	if (!bInfiniteAmmo)
	{
		if (HasAuthority())
		{
			CurrentAmmo--;
			OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize, CurrentReserveAmmo);
		}
		else
		{
			CurrentAmmo = FMath::Max(0, CurrentAmmo - 1);
			OnAmmoChanged.Broadcast(CurrentAmmo, MagazineSize, CurrentReserveAmmo);
		}
	}

	// 3. 循环发射 8 颗独立弹丸
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	QueryParams.AddIgnoredActor(OwnerChar);
	QueryParams.bTraceComplex = true;
	QueryParams.bReturnPhysicalMaterial = true;

	bool bPlayedFleshSoundThisShot = false;
	bool bPlayedEnvSoundThisShot = false;
	int32 SpawnedImpactVFXCount = 0;

	for (int32 i = 0; i < PelletCount; ++i)
	{
		// 独立锥形随机偏角
		const FVector PelletSpreadDir = FMath::VRandCone(AimDir, FMath::DegreesToRadians(SpreadAngle * 0.5f));
		const FVector CamTraceEnd = CameraLocation + PelletSpreadDir * MaxRange;

		FHitResult CamHit;
		FVector TargetPoint = CamTraceEnd;
		if (GetWorld()->LineTraceSingleByChannel(CamHit, CameraLocation, CamTraceEnd, ECC_Visibility, QueryParams))
		{
			// 只有命中点位于枪口前方时才采用准星收敛落点，防止相机与枪口之间有遮挡时倒打
			if (FVector::DotProduct(CamHit.ImpactPoint - MuzzleLocation, AimDir) > 0.0f)
			{
				TargetPoint = CamHit.ImpactPoint;
			}
		}

		// 枪口连线校验
		const FVector MuzzleTraceEnd = MuzzleLocation + (TargetPoint - MuzzleLocation).GetSafeNormal() * MaxRange;
		FHitResult PelletHit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(PelletHit, MuzzleLocation, MuzzleTraceEnd, ECC_Visibility, QueryParams);

		if (bHit && HasAuthority())
		{
			ProcessHit(PelletHit);

			// 限制单枪受击特效与音效数量：全弹丸伤害照常结算，但同类型受击音效每枪最多响 1 次，特效最多保留 MaxImpactEffectsPerShot 处
			if (SpawnedImpactVFXCount < MaxImpactEffectsPerShot)
			{
				const bool bHitChar = IsCharacterImpactTarget(PelletHit.GetActor());
				const bool bShouldPlaySound = bHitChar ? !bPlayedFleshSoundThisShot : !bPlayedEnvSoundThisShot;
				Multicast_ImpactEffects(PelletHit, bShouldPlaySound);
				SpawnedImpactVFXCount++;
				if (bHitChar)
				{
					bPlayedFleshSoundThisShot = true;
				}
				else
				{
					bPlayedEnvSoundThisShot = true;
				}
			}
		}

		// 播放每颗弹丸的独立曳光烟道
		PlayTracerEffect(MuzzleLocation, bHit ? PelletHit.ImpactPoint : MuzzleTraceEnd);
	}

	// 4. 霰弹枪整枪后坐力与开火视听表现
	PlayLocalFireEffects(bIsADS);

	// 5. 若最后一发打空且存在备弹，立即自动换弹
	TryAutoReloadWhenEmpty();
}