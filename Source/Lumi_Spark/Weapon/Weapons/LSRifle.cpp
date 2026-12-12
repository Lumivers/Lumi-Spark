#include "LSRifle.h"
#include "Core/LSTypes.h"
#include "Weapon/LSRecoilComponent.h"

ALSRifle::ALSRifle()
{
	WeaponDisplayName = FText::FromString(TEXT("突击步枪"));
	WeaponTypeTag = LSTags::TAG_Weapon_Type_Rifle;

	// 步枪基准战斗参数
	FireMode = ELSFireMode::FullAuto;
	FireRate = 600.0f;                  // 600 RPM
	BaseDamage = 35.0f;                 // 单发 35 伤
	HeadshotMultiplier = 2.0f;         // 2.0x 爆头
	MagazineSize = 45;
	CurrentAmmo = 45;
	MaxReserveAmmo = 270;
	CurrentReserveAmmo = 270;
	ReloadTime = 1.8f;

	// 射程与衰减
	MaxRange = 8000.0f;
	DamageDropoffStart = 2000.0f;       // 20 米开始轻微衰减
	DamageDropoffEnd = 5000.0f;         // 50 米衰减到底
	MinDamageMultiplier = 0.55f;

	// 散布控制：前 1~2 发速点/短点极高精准度，持续扫射散布急剧放大以鼓励点射
	BaseSpread = 0.25f;
	MaxSpread = 6.8f;
	SpreadIncreasePerShot = 0.60f;      // 约 11 发无脑扫射打满扩散惩罚
	SpreadRecoveryRate = 8.5f;          // 停火速点间隙迅速回正
	ADSSpreadMultiplier = 0.30f;

	// 步枪专用镜头后坐力：前 3 发点射稳重、中后段每 5 发同向平滑 S 型波浪推进（避免逐发抽搐），衔接低频正弦扫射
	if (RecoilComponent)
	{
		const TArray<FVector2D> RiflePattern = {
			// 第 1~3 发：点射黄金窗，轻度垂直上抬
			FVector2D( 0.00f, 0.17f),
			FVector2D( 0.01f, 0.20f),
			FVector2D( 0.02f, 0.22f),
			// 第 4~8 发：连续 5 发温和右偏波段
			FVector2D( 0.05f, 0.24f),
			FVector2D( 0.08f, 0.25f),
			FVector2D( 0.10f, 0.24f),
			FVector2D( 0.08f, 0.22f),
			FVector2D( 0.04f, 0.21f),
			// 第 9~13 发：过零平滑切入连续 5 发温和左偏波段
			FVector2D(-0.04f, 0.20f),
			FVector2D(-0.08f, 0.19f),
			FVector2D(-0.10f, 0.18f),
			FVector2D(-0.08f, 0.17f),
			FVector2D(-0.04f, 0.17f)
		};
		RecoilComponent->ConfigureRecoilDefaults(RiflePattern, 1.0f, 6.0f, 0.72f, 10.5f, true, 0.06f, 5, 0.12f, 0.14f);
	}

	// 步枪战术飞行弹道参数（800 m/s 高初速，2.0 米尾迹，开启飞行受击时钟同步）
	BulletTracerSpeed = 800.0f;
	TracerRibbonLength = 2.0f;
	bUseDirectTraceEndTiming = true;
}

void ALSRifle::ToggleFireMode()
{
	if (bIsFiring)
	{
		StopFire();
	}

	FireMode = (FireMode == ELSFireMode::FullAuto) ? ELSFireMode::SemiAuto : ELSFireMode::FullAuto;
	OnFireModeSwitched.Broadcast(FireMode);
}