#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/LSInteractableInterface.h"
#include "LSAmmoSupplyPoint.generated.h"

class UBoxComponent;
class UStaticMeshComponent;
class UTextRenderComponent;
class USoundBase;
class USoundAttenuation;
class UNiagaraSystem;
class UParticleSystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLSAmmoSupplied, AActor*, Interactor, int32, AddedAmmo);

/**
 * 战术弹药补给点 (ALSAmmoSupplyPoint)
 * 实现通用交互接口，支持长按/瞬发、使用次数限制、冷却恢复与网络同步状态
 */
UCLASS()
class LUMI_SPARK_API ALSAmmoSupplyPoint : public AActor, public ILSInteractableInterface
{
	GENERATED_BODY()

public:
	ALSAmmoSupplyPoint();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ─── ILSInteractableInterface 交互接口 ───
	virtual bool CanInteract(AActor* Interactor) const override;
	virtual FText GetInteractPrompt(AActor* Interactor) const override;
	virtual FText GetUnavailablePrompt(AActor* Interactor) const override;
	virtual float GetInteractDuration(AActor* Interactor) const override { return InteractDuration; }
	virtual void OnInteractStart(AActor* Interactor) override;
	virtual void OnInteractComplete(AActor* Interactor) override;

	// ─── 补给点状态查询 ───
	UFUNCTION(BlueprintPure, Category = "Supply")
	bool IsAvailable() const;

	UFUNCTION(BlueprintPure, Category = "Supply")
	bool IsDepleted() const { return MaxUses > 0 && RemainingUses <= 0; }

	UFUNCTION(BlueprintPure, Category = "Supply")
	float GetRemainingCooldown() const;

	UFUNCTION(BlueprintPure, Category = "Supply")
	int32 GetRemainingUses() const { return RemainingUses; }

	// 补给成功事件委托
	UPROPERTY(BlueprintAssignable, Category = "Supply|Events")
	FOnLSAmmoSupplied OnAmmoSupplied;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// ─── 基础组件 ───
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Supply|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Supply|Components")
	TObjectPtr<UStaticMeshComponent> SupplyMesh;

	/** 扩大视线射线捕获范围的交互触发盒（阻挡 ECC_Visibility，避免箱体过小难瞄准） */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Supply|Components")
	TObjectPtr<UBoxComponent> InteractionBox;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Supply|Components")
	TObjectPtr<UTextRenderComponent> StatusLabelText;

	// ─── 策划配置参数 ───
	/** 补给点显示名称 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config")
	FText SupplyDisplayName;

	/** 交互长按时长（秒；0.0 表示按下 F 瞬发，>0 表示长按读条） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float InteractDuration = 1.0f;

	/** 每次补给恢复的最大备弹比例（1.0 = 主副武器备弹直接补满，0.5 = 恢复 50% 最大备弹） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float RefillRatio = 1.0f;

	/** 最大可使用次数（<= 0 表示无限次使用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config")
	int32 MaxUses = 3;

	/** 每次使用后的冷却时间（秒；<= 0 表示无冷却） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float CooldownDuration = 15.0f;

	/** 次数耗尽时是否隐藏箱体网格（false 时保持可见并显示耗尽文字） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Supply|Config")
	bool bHideMeshWhenDepleted = false;

	// ─── 视听反馈资源 ───
	/** 开始长按补给箱时的开箱提示音 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supply|Effects")
	TObjectPtr<USoundBase> SupplyStartSound;

	/** 补给完成瞬间音效 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supply|Effects")
	TObjectPtr<USoundBase> SupplySound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supply|Effects")
	TObjectPtr<USoundAttenuation> SupplySoundAttenuation;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supply|Effects")
	TObjectPtr<UNiagaraSystem> SupplyNiagara;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supply|Effects")
	TObjectPtr<UParticleSystem> SupplyEmitter;

	// ─── 网络复制状态 ───
	UPROPERTY(ReplicatedUsing = OnRep_SupplyState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Supply|State")
	int32 RemainingUses = 3;

	UPROPERTY(ReplicatedUsing = OnRep_SupplyState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Supply|State")
	bool bIsOnCooldown = false;

	UPROPERTY(ReplicatedUsing = OnRep_SupplyState)
	double CooldownEndWorldTime = 0.0;

	UFUNCTION()
	void OnRep_SupplyState();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_PlaySupplyFeedback(AActor* Interactor, int32 AddedAmmo);

private:
	void HandleCooldownFinished();
	void UpdateVisualState();
	void RefreshCooldownLabelTimer();
	double GetSyncedWorldTime() const;

	FTimerHandle CooldownTimerHandle;
	FTimerHandle LabelRefreshTimerHandle;
};
