// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "LSCameraComponent.generated.h"

class USpringArmComponent;
class UMeshComponent;
class UMaterialInstanceDynamic;

/** 第三人称视角模式枚举 */
UENUM(BlueprintType)
enum class ELSCameraMode : uint8
{
	ThirdPerson     UMETA(DisplayName = "Third Person"),    // 第三人称自由漫游（默认）
	OverShoulder    UMETA(DisplayName = "Over Shoulder")    // 过肩瞄准 (ADS)
};

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class LUMI_SPARK_API ULSCameraComponent : public UCameraComponent
{
	GENERATED_BODY()
	
public:
	ULSCameraComponent();
	
	// ═══ 当前视角模式 ═══
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Mode")
	ELSCameraMode CurrentMode = ELSCameraMode::ThirdPerson;
	
	// ═══ 第三人称自由视角参数配置 ═══
	UPROPERTY(EditDefaultsOnly, Category = "Camera|TPS")
	float TPSArmLength = 300.f; // 第三人称弹簧臂距离
	
	UPROPERTY(EditDefaultsOnly, Category = "Camera|TPS")
	float TPSFov = 80.f;
	
	// ═══ 过肩瞄准参数配置 ═══
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Shoulder")
	FVector ShoulderOffset = FVector(0.f, 60.f, 60.f); // 右肩偏移
	
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Shoulder")
	float ShoulderFov = 65.f; // 开镜/过肩收窄 FOV
	
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Transition")
	float TransitionSpeed = 12.f; // 视角切换平滑插值速率
	
	// ═══ 垂直高程阻尼与死区滤波配置 ═══
	/** 是否开启垂直高程延后平滑（解决翻墙攀爬镜头瞬间冲天脱节） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing")
	bool bEnableVerticalDamping = true;

	/** 垂直滤波死区半高（cm，小于此阈值的奔跑颠簸/碎石微小起伏将被完全过滤，防晕防震） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing", meta = (ClampMin = "0.0", ClampMax = "25.0"))
	float VerticalDeadZone = 7.0f;

	/** 爬墙/上升时的延后平滑速率（推荐 1.8~2.5，速度越慢越延后，营造动作优先、镜头悠移的鲜明对比） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing", meta = (ClampMin = "0.5", ClampMax = "20.0"))
	float UpwardSmoothingSpeed = 2.0f;

	/** 下落/降落时的平滑速率（推荐 7.0~10.0，快速跟进防止镜头悬空过久） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing", meta = (ClampMin = "1.0", ClampMax = "20.0"))
	float DownwardSmoothingSpeed = 8.0f;

	/** 最大允许的高度滞后距离（cm，推荐 140~180cm，避免攀爬 2 米高台时滞后被过早截断） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing", meta = (ClampMin = "20.0", ClampMax = "300.0"))
	float MaxVerticalLagDistance = 160.0f;

	/** 是否开启弹簧臂水平位移弹性滞后（消除机械硬拉扯） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing")
	bool bEnableCameraLag = false;

	/** 水平位移滞后速率（推荐 12~16，既灵敏跟手又具备影视级平滑质感） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Smoothing", meta = (ClampMin = "1.0"))
	float CameraLagSpeed = 14.0f;

	// ═══ 靠墙近距离角色虚化防穿模配置 ═══
	/** 是否开启靠墙挤压时的角色/武器距离渐隐虚化（防相机穿进角色模型遮挡视野） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera|Fade")
	bool bEnableCharacterDistanceFade = true;

	/** 驱动角色与武器材质 Dither 虚化的标量参数名（0=全隐，1=实体） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade")
	FName CharacterFadeParamName = FName(TEXT("CameraFadeAlpha"));

	/** 虚化测距锚点相对角色中心点高度偏移（cm，约肩颈胸口高度） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade")
	float FadeAnchorHeightOffset = 52.0f;

	/** 开始产生渐隐虚化的相机距离（cm；普通 TPS 约 285cm、过肩 ADS 约 155cm，均远大于此阈值） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade", meta = (ClampMin = "20.0"))
	float FadeStartDistance = 125.0f;

	/** 完全渐隐至透明（Alpha=0）的相机距离（cm） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade", meta = (ClampMin = "10.0"))
	float FadeEndDistance = 68.0f;

	/** 极近距离硬隐藏兜底阈值（cm；若附着材质未接入虚化参数或挤进墙角时直接本地隐藏网格体） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade", meta = (ClampMin = "0.0"))
	float HardHideDistance = 58.0f;

	/** 虚化透明度的插值过渡速率 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Camera|Fade", meta = (ClampMin = "1.0"))
	float FadeInterpSpeed = 18.0f;

	// ═══ 控制接口（供 Controller / Character 调用） ═══
	UFUNCTION(BlueprintCallable, Category="Camera")
	void SetCameraMode(ELSCameraMode NewMode);

	// 滚轮缩放第三人称视角臂长
	UFUNCTION(BlueprintCallable, Category="Camera")
	void AdjustCameraZoom(float ZoomDelta);

	// 受击瞬间触发一次克制的广角 FOV 微脉冲，并由 Tick 平滑回弹至 TargetFov（不干扰瞄准准星）
	UFUNCTION(BlueprintCallable, Category="Camera|HitFeedback")
	void TriggerHitFovPunch(float FovDelta);

	UPROPERTY(EditDefaultsOnly, Category = "Camera|TPS")
	float MinArmLength = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|TPS")
	float MaxArmLength = 550.f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera|TPS")
	float ZoomStep = 35.f;

	UFUNCTION(BlueprintCallable, Category="Camera")
	void EnterADS(); // 开镜/进入过肩瞄准
	
	UFUNCTION(BlueprintCallable, Category="Camera")
	void ExitADS(); // 退出开镜
	
	UFUNCTION(BlueprintCallable, Category="Camera")
	FORCEINLINE bool IsADS() const { return bIsInADS; }
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
public:
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
private:
	ELSCameraMode PreADSMode = ELSCameraMode::ThirdPerson;
	float TargetArmLength = 280.0f;
	float CustomTPSArmLength = 280.0f;
	FVector TargetSocketOffset = FVector(0.0f, 50.0f, 65.0f);
	bool bIsInADS = false;
	float TargetFov = 80.f;
	
	// 逐帧更新摄像机平滑插值与防穿墙检测
	void UpdateCameraInterpolation(float DeltaTime);

	// 逐帧计算相机到角色肩颈锚点距离并驱动角色/武器虚化防穿模
	void UpdateCharacterDistanceFade(float DeltaTime);

	// 扫描并缓存角色自身与附着武器网格体及其支持 CameraFadeAlpha 的动态材质实例
	void RefreshFadeMaterialTargets();

	// 统一应用当前虚化透明度与近距硬隐藏状态
	void ApplyCharacterFadeState(float InAlpha, bool bInHardHide);

	// 维护的世界平滑高程目标
	float SmoothedCameraPivotWorldZ = 0.0f;
	bool bHasInitializedWorldZ = false;

	// 动态垂直高程补偿值（当前平滑结果）
	float CurrentVerticalCompensationZ = 0.0f;

	// 距离虚化运行时状态
	float CurrentFadeAlpha = 1.0f;
	bool bHardHiddenByCamera = false;
	bool bHasAppliedFadeState = false;
	int32 LastFadeMeshSignature = -1;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UMeshComponent>> CachedFadeMeshes;

	UPROPERTY(Transient)
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> CachedFadeMIDs;

	// 缓存的父级角色弱引用
	UPROPERTY(Transient)
	TWeakObjectPtr<class ACharacter> CachedOwnerCharacter;
};
