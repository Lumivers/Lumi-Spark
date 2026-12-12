#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "LSThrowableComponent.generated.h"

class ALSGrenadeBase;
class UStaticMesh;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSGrenadeCountChanged, int32, CurrentCount, int32, MaxCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnLSThrowTrajectoryUpdated, const TArray<FVector>&, PathPoints, const FHitResult&, HitResult, bool, bHitValid);

/**
 * 战术投掷物管理组件 (ULSThrowableComponent)
 * 挂载于角色，管理手雷库存与冷却，长按 [G] 运行抛物线预测，松开调用服务端权威投掷 RPC
 */
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class LUMI_SPARK_API ULSThrowableComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	ULSThrowableComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ─── 预瞄与投掷控制 ───
	UFUNCTION(BlueprintCallable, Category = "Throwable")
	void StartAimingThrow();

	UFUNCTION(BlueprintCallable, Category = "Throwable")
	void StopAimingThrow(bool bCancel = false);

	UFUNCTION(BlueprintCallable, Category = "Throwable")
	bool CanThrow() const;

	// 战利品补给手雷
	UFUNCTION(BlueprintCallable, Category = "Throwable")
	void AddGrenades(int32 Amount);

	// 属性查询
	UFUNCTION(BlueprintPure, Category = "Throwable")
	int32 GetCurrentGrenadeCount() const { return CurrentGrenadeCount; }

	UFUNCTION(BlueprintPure, Category = "Throwable")
	int32 GetMaxGrenadeCount() const { return MaxGrenadeCount; }

	UFUNCTION(BlueprintPure, Category = "Throwable")
	bool IsAimingThrow() const { return bIsAimingThrow; }

	// ─── 表现广播 ───
	UPROPERTY(BlueprintAssignable, Category = "Throwable|Events")
	FOnLSGrenadeCountChanged OnGrenadeCountChanged;

	UPROPERTY(BlueprintAssignable, Category = "Throwable|Events")
	FOnLSThrowTrajectoryUpdated OnThrowTrajectoryUpdated;

protected:
	// 服务端权威生成投掷物实体并扣除库存
	UFUNCTION(Server, Reliable)
	void Server_ThrowGrenade(FVector LaunchOrigin, FVector LaunchVelocity);

	// 实时计算抛物线路径
	void UpdateTrajectoryPrediction();

	// 获取起点与初速度向量
	bool GetLaunchOriginAndVelocity(FVector& OutOrigin, FVector& OutVelocity) const;

	// 动态解析出战角色对应的元素手雷类
	TSubclassOf<ALSGrenadeBase> ResolveGrenadeClass() const;

	// 初始化或获取纯运行时渲染组件（替代 Shipping 下被剔除的 DrawDebug 绘制）
	void EnsureTrajectoryVisualComponents();

	// 统一配置轨迹预览用的非碰撞/非阴影临时图元属性
	void ConfigureVisualPrimitive(UPrimitiveComponent* PrimComp, UMaterialInterface* Material) const;

	// 刷新抛物线弧段、落点圆环与中心落点标记实例
	void UpdateTrajectoryVisuals(const TArray<FVector>& PathPoints, const FHitResult& HitResult, bool bHit);

	// 隐藏并清空轨迹预览图元
	void HideTrajectoryVisuals();

	UFUNCTION()
	void OnRep_CurrentGrenadeCount();

protected:
	// 当前手雷数量（权威同步）
	UPROPERTY(ReplicatedUsing = OnRep_CurrentGrenadeCount, VisibleInstanceOnly, BlueprintReadOnly, Category = "Throwable")
	int32 CurrentGrenadeCount = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable", meta = (ClampMin = "1"))
	int32 MaxGrenadeCount = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable", meta = (ClampMin = "0.2"))
	float ThrowCooldown = 1.0f;

	// 投掷力道初速度大小 (cm/s)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable")
	float ThrowForce = 1600.0f;

	// 默认手雷类兜底
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable")
	TSubclassOf<ALSGrenadeBase> DefaultGrenadeClass;

	// 轨迹模拟时长上限（秒）
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Prediction")
	float MaxSimTime = 3.0f;

	// 碰撞检测通道
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Prediction")
	TEnumAsByte<ECollisionChannel> PredictionTraceChannel = ECC_Visibility;

	// ─── 轨迹可视化配置（Cooker 强引用，确保 Shipping 打包必收录） ───
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	TObjectPtr<UStaticMesh> TrajectorySegmentMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	TObjectPtr<UStaticMesh> ImpactMarkerMesh = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	TObjectPtr<UMaterialInterface> TrajectoryMaterial = nullptr;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	FLinearColor TrajectoryArcColor = FLinearColor(0.06f, 0.90f, 0.42f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	FLinearColor LandingRingColor = FLinearColor(0.04f, 0.85f, 0.98f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals")
	FLinearColor LandingPointColor = FLinearColor(1.0f, 0.22f, 0.16f, 1.0f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals", meta = (ClampMin = "0.5"))
	float TrajectoryTubeDiameter = 2.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals", meta = (ClampMin = "0.25", ClampMax = "1.05"))
	float TrajectoryDashFillRatio = 0.78f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals", meta = (ClampMin = "10.0"))
	float LandingRingRadius = 50.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Throwable|Visuals", meta = (ClampMin = "8", ClampMax = "64"))
	int32 LandingRingSegments = 24;

private:
	bool bIsAimingThrow = false;
	float LastThrowTime = -10.0f;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> TrajectoryArcISM = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> LandingRingISM = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> LandingPointMesh = nullptr;
};