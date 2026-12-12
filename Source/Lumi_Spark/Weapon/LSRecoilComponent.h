#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LSRecoilComponent.generated.h"

/**
 * 武器后坐力与视角回正组件
 * 支持程序化弹道模式（Pattern Recoil）、开镜倍率衰减、随机扰动以及停火平滑回正
 */
UCLASS(ClassGroup=(Weapon), meta=(BlueprintSpawnableComponent))
class LUMI_SPARK_API ULSRecoilComponent : public UActorComponent
{
	GENERATED_BODY()
	
public:
	ULSRecoilComponent();
	
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	
	//核心控制接口
	
	//单次射击时调用，计算当前发数偏移并施加至视口，同时累加回正池
	UFUNCTION(BlueprintCallable, Category = "Weapon|Recoil")
	void ApplyRecoil(bool bIsADS = false);
	
	//开始持续射击（全自动连射调用）
	UFUNCTION(BlueprintCallable, Category = "Weapon|Recoil")
	void StartRecoil();
	
	//停止射击：触发平滑回正，并重置弹道模式索引
	UFUNCTION(BlueprintCallable, Category = "Weapon|Recoil")
	void StopRecoil();
	
	//换弹或切枪时彻底重置后坐力状态
	UFUNCTION(BlueprintCallable, Category = "Weapon|Recoil")
	void ResetRecoil();
	
	// 设置后坐力弹道序列
	UFUNCTION(BlueprintCallable, Category = "Weapon|Recoil")
	void SetRecoilPattern(const TArray<FVector2D>& InPattern) { RecoilPattern = InPattern; }
	
	// 获取后坐力弹道序列
	UFUNCTION(BlueprintPure, Category = "Weapon|Recoil")
	const TArray<FVector2D>& GetRecoilPattern() const { return RecoilPattern; }

	// 批量配置武器默认后坐力参数（供武器子类构造函数初始化差异化手感，仍可被蓝图覆写）
	void ConfigureRecoilDefaults(const TArray<FVector2D>& InPattern, float InMultiplier, float InMaxVerticalPitch, float InADSRecoilMultiplier, float InRecoverySpeed, bool bInEnableRecovery, float InRandomSpreadFactor = 0.06f, int32 InHorizontalSwayWaveShots = 5, float InSprayHorizontalJitter = 0.12f, float InSprayVerticalClimb = 0.14f);
	
protected:
	//后坐力模式配置
	
	//预定义弹道序列：每发子弹的（yaw左右偏，pitch上抬量）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern")
	TArray<FVector2D> RecoilPattern;
	
	//全局后坐力强度倍率
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Modifier", meta = (ClampMin = "0.0"))
	float RecoilMultiplier = 1.0f;
	
	//最大垂直累计后坐力天花板（度），达到后垂直不再上抬，防止视角升空
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Modifier", meta = (ClampMin = "0.0"))
	float MaxVerticalPitch = 6.0f;
	
	//开镜瞄准时的后坐力倍率（默认减小30抖动）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Modifier", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ADSRecoilMultiplier = 0.7f;
	
	//停止射击后准星平滑回正倍率
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Recovery", meta = (ClampMin = "0.0"))
	float RecoverySpeed = 10.5f;
	
	//在固定弹道基础上叠加的伪随机扰动半径
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.0"))
	float RandomSpreadFactor = 0.06f;

	// 停火超过该时间间隔后重置弹道索引（秒），鼓励节奏速点、避免瞬松瞬点白嫖首发低后坐
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.02"))
	float PatternResetDelay = 0.22f;

	// 前几发属于精准点射黄金窗口（随机横摆大幅收敛）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0", ClampMax = "10"))
	int32 FirstShotPrecisionCount = 3;

	// 点射窗口内的随机扰动缩放（越小前几发点射越稳）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EarlyShotRandomScale = 0.20f;

	// 持续扫射阶段每半个摆动周期的连续同向发数（例如 5 发约 0.5s 向同一侧推进后平滑换向，避免逐发抽搐）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "1", ClampMax = "20"))
	int32 HorizontalSwayWaveShots = 5;

	// 持续扫射超出预设弹道序列后的水平波浪峰值扯动幅度（度/发）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.0"))
	float SprayPatternHorizontalJitter = 0.12f;

	// 持续扫射超出预设弹道序列后仍保留的垂直上抬压力（直到撞上 MaxVerticalPitch）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.0"))
	float SprayPatternVerticalClimb = 0.14f;

	// 扫射中后段每多一发额外叠加的随机扰动倍率增长系数
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Pattern", meta = (ClampMin = "0.0"))
	float SprayRandomBoostPerShot = 0.08f;
	
	//是否启用停火后自动回正
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Recovery")
	bool bEnableRecovery = true;

	// 是否开启开火后坐力多帧平滑推入（避免单帧硬抬打断甩枪平滑手感）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Smoothing")
	bool bUseSmoothRecoilApply = true;

	// 开火后坐力平滑推入视角的插值速率（值越大越脆，推荐 20~35）
	UPROPERTY(EditDefaultsOnly, Category = "Recoil|Smoothing", meta = (ClampMin = "1.0", EditCondition = "bUseSmoothRecoilApply"))
	float RecoilApplyInterpSpeed = 28.0f;
	
private:
	//当前连射第几发
	int32 CurrentPatternIndex = 0;

	// 上次触发 ApplyRecoil 的世界时间，用于判定点射停顿重置
	double LastRecoilShotTime = -1.0;
	
	//是否出于开火连射中
	bool bIsFiring = false;
	
	//累积尚未回正的 (Yaw, Pitch) 偏移量
	FVector2D AccumulatedRecoil = FVector2D::ZeroVector;

	// 待平滑推入视角的缓冲后坐力偏移量
	FVector2D PendingRecoilOffset = FVector2D::ZeroVector;
	
	//获取拥有该武器/组件的玩家控制器
	APlayerController* GetPlayerController() const;
	
	//施加旋转输入至控制器
	void ApplyInputToController(float PitchDelta, float YawDelta);
	
	///执行Tick平滑回正
	void ProcessRecovery(float DeltaTime);
};