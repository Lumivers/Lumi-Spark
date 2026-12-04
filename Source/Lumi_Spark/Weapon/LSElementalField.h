#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "Core/LSTypes.h"
#include "LSElementalField.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class USphereComponent;

/**
 * 残留元素领域实体 (ALSElementalField)
 * 手雷爆炸后在地面生成并持续存在，定时器周期性施加元素附着与特色效果；
 * 若为风元素（Element.Anemo），额外启用高频螺旋聚怪牵引，并预留 Niagara 粒子槽位供接入自定义特效
 */
UCLASS()
class LUMI_SPARK_API ALSElementalField : public AActor
{
	GENERATED_BODY()

public:
	ALSElementalField();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** 初始化领域属性（由手雷在爆炸生成时注入） */
	void InitializeField(FGameplayTag InElementTag, AActor* InInstigator, float InDuration = 3.5f, float InRadius = 350.0f);

	/** 查询领域所属元素标签 */
	FORCEINLINE FGameplayTag GetElementTag() const { return ElementTag; }

protected:
	/** 定时器周期结算（0.5s 节拍，元素附着与 DoT） */
	UFUNCTION()
	void HandlePeriodicTick();

	/** 风旋高频牵引节拍（权威服务端运行，使敌人螺旋向风眼中心汇聚） */
	UFUNCTION()
	void HandleAnemoPullTick();

	UFUNCTION()
	void OnRep_FieldConfig();

	void ConfigureFieldState();
	void SpawnFieldNiagaraIfConfigured();
	UNiagaraSystem* GetEffectiveFieldNiagaraSystem() const;
	void ApplyFieldTickDamageAndElement(AActor* Victim, float DamageAmount);

	FColor GetFieldDebugColor() const;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USphereComponent> FieldSphere;

	UPROPERTY(ReplicatedUsing = OnRep_FieldConfig, EditDefaultsOnly, BlueprintReadOnly, Category = "Field")
	float Duration = 3.5f;

	UPROPERTY(ReplicatedUsing = OnRep_FieldConfig, EditDefaultsOnly, BlueprintReadOnly, Category = "Field")
	float FieldRadius = 350.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field")
	float TickInterval = 0.5f;

	/** 领域所属元素 Tag */
	UPROPERTY(ReplicatedUsing = OnRep_FieldConfig, VisibleInstanceOnly, BlueprintReadOnly, Category = "Field")
	FGameplayTag ElementTag;

	/** 自定义领域 Niagara 粒子特效槽位（配置后自动生成并附着于领域中心，且关闭调试圆圈） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Effects")
	TObjectPtr<UNiagaraSystem> FieldNiagaraSystem = nullptr;

	/** 风旋领域（Element.Anemo）默认 Niagara 特效（避免误套用到火/冰/水/雷领域） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Effects")
	TObjectPtr<UNiagaraSystem> AnemoFieldNiagaraSystem = nullptr;

	/** 火海单次 DoT 伤害 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Pyro")
	float FireDoTDamage = 15.0f;

	/** 冰霜减速乘率 (0.6 代表降低 40% 移动速度) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Cryo")
	float IceSlowMultiplier = 0.6f;

	// ═══ 风旋聚怪物理参数 ═══

	/** 风旋聚怪牵引节拍（秒） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.02"))
	float AnemoPullInterval = 0.08f;

	/** 风旋向心牵引速度 (cm/s) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "50.0"))
	float AnemoPullSpeed = 540.0f;

	/** 螺旋切向环绕比例（0 = 直线吸附，>0 = 带旋涡切向拖曳） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AnemoSwirlTangentRatio = 0.35f;

	/** 风眼中心稳定半径 (cm)：进入该半径后只轻度环绕，避免聚拢敌人相互抖动弹开 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "15.0"))
	float AnemoCoreDeadZoneRadius = 60.0f;

	/** 地面起吸辅助抬升速度 (cm/s，仅地面受吸瞬时使用，抵消地面静摩擦) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.0"))
	float AnemoGroundLiftSpeed = 38.0f;

	/** 处于风旋内敌人的自主移速压制比例 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float AnemoEnemySlowMultiplier = 0.25f;

	/** 霸体敌人受风旋牵引的缩放比例（0 表示霸体完全免疫吸力） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AnemoSuperArmorPullScale = 0.25f;

	/** 风旋周期风切伤害（0.5s 一跳，0 关闭） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Field|Anemo", meta = (ClampMin = "0.0"))
	float AnemoVortexTickDamage = 6.0f;

	/** 领域施加者 */
	UPROPERTY()
	TObjectPtr<AActor> FieldInstigator = nullptr;

private:
	FTimerHandle PeriodicTimerHandle;
	FTimerHandle AnemoPullTimerHandle;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> ActiveFieldNiagaraComp = nullptr;
};
