#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Core/LSTypes.h"
#include "LSLauncherProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;
class UPointLightComponent;
class UParticleSystem;
class UNiagaraSystem;
class USoundBase;
class USoundAttenuation;

/**
 * 榴弹物理投射物实体 (ALSLauncherProjectile)
 * 物理弹道抛物线飞行、撞击敌人直接引爆或撞地后 2.0s 延时引信、范围 AoE 伤害与 2U 强元素附着
 */
UCLASS()
class LUMI_SPARK_API ALSLauncherProjectile : public AActor
{
	GENERATED_BODY()

public:
	ALSLauncherProjectile();

	virtual void BeginPlay() override;

	// 初始化弹头属性（由发射器在 Spawn 时注入）
	void InitializeProjectile(
		float InDamage,
		FGameplayTag InElement,
		ELSElementGauge InGauge,
		AActor* InShooter,
		UNiagaraSystem* InExplosionNiagara = nullptr,
		USoundBase* InExplosionSound = nullptr
	);

	UFUNCTION()
	void OnProjectileHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	// 引爆
	UFUNCTION(BlueprintCallable, Category = "Launcher|Combat")
	void Explode();

	// 查询弹头元素类型（供受击目标破盾与抗性系统读取）
	FORCEINLINE FGameplayTag GetElementTag() const { return ElementTag; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> ProjectileMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> ProjectileLight;

	// 爆炸半径
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float ExplosionRadius = 450.0f;

	// 基础爆炸伤害
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float ExplosionDamage = 200.0f;

	// 撞击任意表面（地面/墙体/敌人）是否直接瞬爆（关闭时恢复落地延时引信与弹跳）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat")
	bool bExplodeOnAnyHit = true;

	// 撞击硬表面后的自爆延时（仅在 bExplodeOnAnyHit=false 时生效）
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float FuseDelay = 1.6f;

	// 是否在炸点绘制调试范围线框（默认关闭）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "FX|Debug")
	bool bDrawDebugExplosionRadius = false;

	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	FGameplayTag ElementTag;

	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	ELSElementGauge ElementGauge = ELSElementGauge::Heavy;

	// 重型榴弹命中是否豁免附着内置冷却（默认开启，确保切火榴弹必能引爆挂冰目标触发融化）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Combat")
	bool bBypassElementICD = true;

	// 视听表现（优先使用 Niagara 爆炸特效，留空则回退 Cascade 与简易爆震光环）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FX")
	TObjectPtr<UNiagaraSystem> ExplosionNiagara;

	UPROPERTY(EditDefaultsOnly, Category = "FX")
	TObjectPtr<UParticleSystem> ExplosionFX;

	UPROPERTY(EditDefaultsOnly, Category = "FX")
	TObjectPtr<USoundBase> ExplosionSound;

	UPROPERTY(EditDefaultsOnly, Category = "FX")
	TObjectPtr<USoundAttenuation> ExplosionSoundAttenuation;

	// 多播爆炸视听表现（确保客户端也能同步看到火光并听到爆炸）
	UFUNCTION(NetMulticast, Reliable)
	void Multicast_PlayExplosionFX(const FVector_NetQuantize& ExplosionLoc);

private:
	UPROPERTY()
	TObjectPtr<AActor> ShooterActor = nullptr;

	FTimerHandle FuseTimerHandle;
	bool bHasExploded = false;
};