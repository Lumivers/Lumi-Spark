#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LSDefenseCore.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UTextRenderComponent;
class UMaterialInstanceDynamic;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLSDefenseCoreHealthChanged, float, CurrentHealth, float, MaxHealth, float, DamageDelta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLSDefenseCoreDestroyed, ALSDefenseCore*, DestroyedCore);

/**
 * 塔防守护核心实体 (ALSDefenseCore)
 * 作为敌军在塔防模式下的首要攻击目标（即玩家需要死守的“基地核心/水晶”）。
 * 具备权威生命值复制、友伤免疫、受击闪红反馈，以及归零后通知 GameMode 判定防线失守。
 */
UCLASS()
class LUMI_SPARK_API ALSDefenseCore : public AActor
{
	GENERATED_BODY()

public:
	ALSDefenseCore();

	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;

	UFUNCTION(BlueprintPure, Category = "DefenseCore")
	float GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category = "DefenseCore")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "DefenseCore")
	float GetHealthRatio() const { return (MaxHealth > 0.0f) ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "DefenseCore")
	bool IsDestroyed() const { return bIsDestroyed; }

	UFUNCTION(BlueprintPure, Category = "DefenseCore")
	FText GetCoreDisplayName() const { return CoreDisplayName; }

	/** 重置核心血量与存活状态（供测试或重新开波使用） */
	UFUNCTION(BlueprintCallable, Category = "DefenseCore")
	void ResetCoreHealth();

	UPROPERTY(BlueprintAssignable, Category = "DefenseCore|Events")
	FOnLSDefenseCoreHealthChanged OnCoreHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "DefenseCore|Events")
	FOnLSDefenseCoreDestroyed OnCoreDestroyed;

protected:
	virtual void BeginPlay() override;

	// ─── 组件层级 ───
	/** 主体碰撞胶囊（与角色胶囊高度匹配，保证近战怪物可正常贴脸判定出招） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UCapsuleComponent> CoreCollision;

	/** 底座圆盘 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UStaticMeshComponent> PedestalMesh;

	/** 悬浮发光核心晶体 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UStaticMeshComponent> CrystalMesh;

	/** 核心外环 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UStaticMeshComponent> HaloRingMesh;

	/** 核心点光源 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UPointLightComponent> CoreLight;

	/** 头顶 3D 完整度文字提示 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "DefenseCore|Components")
	TObjectPtr<UTextRenderComponent> HealthLabelText;

	// ─── 可配置数值（方便策划在蓝图/关卡细节面板直接调优） ───
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DefenseCore|Config")
	FText CoreDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DefenseCore|Config", meta = (ClampMin = "100.0", UIMin = "100.0"))
	float MaxHealth = 1500.0f;

	/** 核心归零时是否立即触发全队战败结算 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DefenseCore|Config")
	bool bTriggerRaidDefeatOnDestroy = true;

	/** 核心受击提示音（可选） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DefenseCore|Audio")
	TObjectPtr<USoundBase> CoreHitSound;

	/** 核心被摧毁提示音（可选） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DefenseCore|Audio")
	TObjectPtr<USoundBase> CoreDestroyedSound;

	// ─── 复制状态 ───
	UPROPERTY(ReplicatedUsing = OnRep_HealthState, VisibleInstanceOnly, BlueprintReadOnly, Category = "DefenseCore|State")
	float CurrentHealth = 1500.0f;

	UPROPERTY(ReplicatedUsing = OnRep_HealthState, VisibleInstanceOnly, BlueprintReadOnly, Category = "DefenseCore|State")
	bool bIsDestroyed = false;

	UFUNCTION()
	void OnRep_HealthState();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlayHitFeedback(bool bDestroyedNow);

private:
	void UpdateVisualAppearance();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CrystalDynMat;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloDynMat;

	float HitFlashAlpha = 0.0f;
	float VisualPulseTime = 0.0f;
};
