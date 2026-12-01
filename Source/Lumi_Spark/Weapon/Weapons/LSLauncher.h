#pragma once

#include "CoreMinimal.h"
#include "Weapon/LSWeaponBase.h"
#include "LSLauncher.generated.h"

class ALSLauncherProjectile;

/**
 * 榴弹发射器 (ALSLauncher)
 * 物理弹道抛物线投射武器，权威生成带有引信的榴弹实体，支持范围轰炸与大面积铺场
 */
UCLASS()
class LUMI_SPARK_API ALSLauncher : public ALSWeaponBase
{
	GENERATED_BODY()

public:
	ALSLauncher();

protected:
	virtual void FireOnce() override;

	// 服务端权威发射物理榴弹投射物
	UFUNCTION(Server, Reliable, WithValidation)
	void Server_LaunchProjectile(const FVector_NetQuantize& MuzzleLoc, const FRotator& LaunchRot);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Launcher")
	TSubclassOf<ALSLauncherProjectile> ProjectileClass;

	// 榴弹命中爆炸时的粒子特效（可直接在 BP_PyroLauncher 里配置，无需另建弹头蓝图）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weapon|Launcher|FX")
	TObjectPtr<UNiagaraSystem> ExplosionNiagara;

	// 榴弹爆炸音效（可直接在 BP_PyroLauncher 里配置）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weapon|Launcher|FX")
	TObjectPtr<USoundBase> ExplosionSound;

	// 发射仰角补偿（度，默认 0° 按准星收敛直指瞄准点；若需远程抛物线高抛可微调为 1.5°~3.0°）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Weapon|Launcher", meta = (ClampMin = "-10.0", ClampMax = "25.0"))
	float LaunchPitchCompensation = 0.0f;
};