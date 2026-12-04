#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "LSMovementComponent.h"
#include "Core/LSTypes.h"
#include "Core/LSInteractableInterface.h"
#include "LSCharacterBase.generated.h"

// 前向声明：基础设施与玩法组件
class ULSCameraComponent;
class USpringArmComponent;
class ULSMovementComponent;
class USkeletalMeshComponent;
class ULSWeaponComponent;
class ULSElementComponent;
class ULSSkillComponent;
class ULSHealthComponent;
class ULSStaminaComponent;
class ULSEnergyComponent;
class ULSThrowableComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class USoundBase;
class UCameraShakeBase;

// 角色受击视觉/方向反馈动态多播委托（供本地玩家 HUD 等系统解耦订阅）
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnLSCharacterHitFeedback, FVector, DamageOrigin, bool, bHasDamageOrigin, bool, bShieldAbsorbedOnly, float, Intensity);

/** 角色模型单个材质槽内已缓存的受击闪白参数快照 */
USTRUCT()
struct FLSCharacterFlashSlotParam
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> MID = nullptr;

	FName ParamName = NAME_None;
	FLinearColor OriginalColor = FLinearColor::White;
};

UCLASS()
class LUMI_SPARK_API ALSCharacterBase : public ACharacter, public ILSInteractableInterface
{
	GENERATED_BODY()

public:
	ALSCharacterBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// 引擎统一承伤入口：内部直接分流至 HealthComponent 权威结算
	virtual float TakeDamage(float DamageAmount, struct FDamageEvent const& DamageEvent, class AController* EventInstigator, AActor* DamageCauser) override;
	
	// ILSInteractableInterface 交互接口实现
	virtual bool CanInteract(AActor* Interactor) const override;
	virtual FText GetInteractPrompt(AActor* Interactor) const override;
	virtual float GetInteractDuration(AActor* Interactor) const override;
	virtual void OnInteractComplete(AActor* Interactor) override;
	
	// ─── 统一组件访问器 ───
	FORCEINLINE USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	FORCEINLINE ULSCameraComponent* GetCameraComponent() const { return CameraComponent; }
	FORCEINLINE ULSMovementComponent* GetLSMovementComponent() const { return Cast<ULSMovementComponent>(GetCharacterMovement()); }
	FORCEINLINE ULSWeaponComponent* GetWeaponComponent() const { return WeaponComponent; }
	FORCEINLINE ULSElementComponent* GetElementComponent() const { return ElementComponent; }
	FORCEINLINE ULSSkillComponent* GetSkillComponent() const { return SkillComponent; }
	FORCEINLINE ULSHealthComponent* GetHealthComponent() const { return HealthComponent; }
	FORCEINLINE ULSStaminaComponent* GetStaminaComponent() const { return StaminaComponent; }
	FORCEINLINE ULSEnergyComponent* GetEnergyComponent() const { return EnergyComponent; }
	FORCEINLINE ULSThrowableComponent* GetThrowableComponent() const { return ThrowableComponent; }

	// 战斗/射击模式：角色是否始终正对准星（指哪转哪，扫射步法）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Rotation")
	bool bAlwaysOrientToControlRotation = true;

	// 动态切换战斗朝向模式（开火或瞄准时锁定准星并通知动画系统进入 Strafe 模式；退出后恢复自由跑动）
	UFUNCTION(BlueprintCallable, Category = "Character|Rotation")
	virtual void SetCombatFacing(bool bEnable);

	// 查询当前是否处于战斗举枪朝向状态（ALS RotationMode == Aiming）
	UFUNCTION(BlueprintPure, Category = "Character|Rotation")
	bool IsCombatFacingActive() const { return bIsCombatFacingActive; }

	// 向底层动画/状态机（如 ALS 蓝图接口）派发旋转模式指令 (0: VelocityDirection, 1: LookingDirection, 2: Aiming)
	UFUNCTION(BlueprintCallable, Category = "Character|Rotation")
	void SetALSRotationMode(uint8 InRotationMode);

	// 向底层动画/状态机（如 ALS 蓝图接口）派发步态指令 (0: Walking, 1: Running, 2: Sprinting)
	UFUNCTION(BlueprintCallable, Category = "Character|Gait")
	void SetALSDesiredGait(uint8 InGait);

	// 向底层动画/状态机（如 ALS 蓝图接口）派发覆层姿态指令 (0: Default, 1: Rifle, 2: Bow, 3: Pistol 1H, etc.)
	UFUNCTION(BlueprintCallable, Category = "Character|Overlay")
	void SetALSOverlayState(uint8 InOverlayState);

	// 向底层动画蓝图派发覆层覆盖状态指令 (0: 默认摆臂, 1: 锁死手臂无晃动稳固姿态 Poses_NoCurves, 2: 全身锁定)
	UFUNCTION(BlueprintCallable, Category = "Character|Overlay")
	void SetALSOverlayOverrideState(int32 InOverrideState);

	// 触发 ALS 原生跳跃与 Mantle（翻越/攀爬）状态机联动 (true: 按下开始, false: 松开结束)
	UFUNCTION(BlueprintCallable, Category = "Character|ALS")
	void ALSJumpAction(bool bPressed);

	// 是否在平时走动时也保持手臂稳固（避免走路时步枪像大钟摆一样夸张摇晃）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|Combat")
	bool bLockArmSwayDuringWalk = true;

	// ═══ 战术开火：角色躯干与脊椎程序化受力后坐 (Spine Procedural Recoil) ═══

	// 当前帧计算出的脊椎后坐旋转偏移（直接连入 AnimGraph 骨骼变换节点）
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Recoil")
	FRotator SpineRecoilRotation = FRotator::ZeroRotator;

	// 当前帧计算出的脊椎后坐位移偏移
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat|Recoil")
	FVector SpineRecoilLocation = FVector::ZeroVector;

	// 单发开火身体后仰角度冲量（Pitch，度，配合枪身形成自然的人枪一体后仰）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float RecoilSpinePitch = 1.0f;

	// 单发开火右肩后挫偏航扭矩（Yaw，度）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float RecoilSpineYaw = 0.25f;

	// 单发开火身体侧倾扰动随机范围（Roll，度）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float RecoilSpineRoll = 0.15f;

	// 单发开火躯干后挫位移冲量（cm）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float RecoilSpineBack = 0.5f;

	// 连续开火最大累计仰角限制（防止全自动连续射击时仰角过大）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float MaxRecoilSpinePitch = 3.5f;

	// 连续开火最大累计后挫位移限制（cm）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float MaxRecoilSpineBack = 1.2f;

	// 躯干后坐力平滑弹性回正阻尼速率（与武器 RecoilRecoverySpeed 严格对齐为 20.0，保持同频回正）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Recoil")
	float RecoilSpineRecoverySpeed = 20.0f;

	// 触发一次躯干受力脉冲（由武器开火或技能调用）
	UFUNCTION(BlueprintCallable, Category = "Combat|Recoil")
	void AddSpineRecoilKick(float Multiplier = 1.0f);

	// ═══ 角色受击视觉与触感反馈（模型闪白 + 镜头受创脉冲 + 受击音效 + HUD 解耦事件） ═══

	/** 本地玩家受击事件（多播到达本地端后触发，供 HUD 绘制受击红晕与方向指示） */
	UPROPERTY(BlueprintAssignable, Category = "Character|HitFeedback")
	FOnLSCharacterHitFeedback OnCharacterHitFeedback;

	/** 是否开启受击角色材质闪白 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	bool bEnableHitFlash = true;

	/** 可选：UE5 原生覆盖闪白材质（SetOverlayMaterial；留空则自动驱动角色材质球参数全通道闪白） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	TObjectPtr<UMaterialInterface> HitFlashOverlayMaterial;

	/** 若配置了 HitFlashOverlayMaterial，可选驱动其中渐隐权重的标量参数名 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	FName HitFlashOverlayAlphaParamName = FName(TEXT("HitFlashAlpha"));

	/** 未配置 OverlayMaterial 时优先探测的向量参数名（默认兼容 M_AnimMan_Default / M_Mannequin_Body 的 BaseColor） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	FName HitFlashColorParamName = FName(TEXT("BaseColor"));

	/** 生命承伤时的角色闪白颜色（HDR > 1 可确保暗部与深色护甲同样显眼闪白） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	FLinearColor HitFlashColor = FLinearColor(4.5f, 4.5f, 4.5f, 1.0f);

	/** 纯护盾吸收伤害时的角色闪光颜色（偏青白提示护盾格挡） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	FLinearColor ShieldHitFlashColor = FLinearColor(1.4f, 3.6f, 5.0f, 1.0f);

	/** 受击闪白持续时长（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback", meta = (ClampMin = "0.02", UIMin = "0.02"))
	float HitFlashDuration = 0.12f;

	/** 受击视觉/抖动触发冷却（秒，防止高射速多弹丸连续刷帧闪屏） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback", meta = (ClampMin = "0.0"))
	float HitFeedbackCooldown = 0.08f;

	/** 受击瞬间叠加到脊椎程序化后坐力的微仰冲量倍率（0 表示关闭） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback", meta = (ClampMin = "0.0"))
	float HitSpineFlinchMultiplier = 0.45f;

	/** 受击瞬间给予摄像机广角 FOV 的轻脉冲回缩角度（度，不偏转准星） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback", meta = (ClampMin = "0.0", ClampMax = "8.0"))
	float HitCameraFovPunchDeg = 1.6f;

	/** 可选：玩家受击时触发的镜头震动资产 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	TSubclassOf<UCameraShakeBase> HitCameraShakeClass;

	/** 可选：本地玩家受击提示音效 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback")
	TObjectPtr<USoundBase> HitSound;

	/** 受击音效触发冷却（秒） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character|HitFeedback", meta = (ClampMin = "0.0"))
	float HitSoundCooldown = 0.18f;

	/** 在当前客户端直接触发一次模型闪白（可供非 TakeDamage 通路的 DoT 扣血兜底调用） */
	UFUNCTION(BlueprintCallable, Category = "Character|HitFeedback")
	void TriggerLocalHitFlash(bool bShieldAbsorbedOnly = false);

	// 角色固有元素属性（供同色微粒判定）
	UFUNCTION(BlueprintPure, Category = "Character|Identity")
	FGameplayTag GetCharacterElementTag() const { return CharacterElementTag; }

	// 存活状态：直接向生命组件查询唯一真相源
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Health")
	bool IsDead() const;

	// 是否已安全撤离（撤离后免疫一切伤害与 AI 索敌）
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Extraction")
	bool IsExtracted() const { return bIsExtracted || ActiveGameplayTags.HasTag(LSTags::TAG_State_Extracted); }

	// 施加撤离成功后的无敌与退场保护（服务端权威调用并同步客户端）
	UFUNCTION(BlueprintCallable, Category = "Extraction")
	void SetExtractedProtection(bool bHideMesh = true, float HideDelay = 0.35f);
	
	// 倒地与救援生命周期
	UFUNCTION(BlueprintCallable, Category = "Health|Downed")
	bool IsDowned() const { return bIsDowned; }
	
	UFUNCTION(BlueprintCallable, Category = "Health|Downed")
	float GetBleedoutRatio() const { return DownedBleedoutMaxTime > 0.0f ? (BleedoutRemainingTimer / DownedBleedoutMaxTime) : 0.0f; }
	
	UFUNCTION(BlueprintCallable, Category = "Health|Downed")
	virtual void EnterDownedState(AActor* Killer);
	
	UFUNCTION(BlueprintCallable, Category = "Health|Downed")
	virtual void Revive(AActor* Reviver, float RestoredHealthPercent = 0.5f);
	
	//角色gameplay容器与状态查询
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "State")
	FGameplayTagContainer ActiveGameplayTags;
	
	UFUNCTION(BlueprintCallable, Category = "State")
	void AddGameplayTag(FGameplayTag Tag) { ActiveGameplayTags.AddTag(Tag); }
	
	UFUNCTION(BlueprintCallable, Category = "State")
	void RemoveGameplayTag(FGameplayTag Tag) { ActiveGameplayTags.RemoveTag(Tag); }
	
	UFUNCTION(BlueprintPure, Category = "State")
	bool HasMatchingGameplayTag(FGameplayTag Tag) const { return ActiveGameplayTags.HasTag(Tag); }
	
	UFUNCTION(BlueprintPure, Category = "State")
	bool HasSuperArmor() const { return ActiveGameplayTags.HasTag(LSTags::TAG_State_SuperArmor); }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSCameraComponent> CameraComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSMovementComponent> LSMovementComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSWeaponComponent> WeaponComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Element", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSElementComponent> ElementComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Skill", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSSkillComponent> SkillComponent;

	// ═══ 三大独立资源组件 ═══
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSHealthComponent> HealthComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stamina", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSStaminaComponent> StaminaComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Energy", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSEnergyComponent> EnergyComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Throwable", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSThrowableComponent> ThrowableComponent;

	// 角色固有属性
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Character|Identity")
	FGameplayTag CharacterElementTag;

	// 倒地网络状态同步
	UPROPERTY(ReplicatedUsing = OnRep_IsDowned, VisibleInstanceOnly, BlueprintReadOnly, Category = "Health|Downed")
	bool bIsDowned = false;

	// 已撤离网络状态同步（控制无敌标签、碰撞关闭与离场隐身）
	UPROPERTY(ReplicatedUsing = OnRep_IsExtracted, VisibleInstanceOnly, BlueprintReadOnly, Category = "Extraction")
	bool bIsExtracted = false;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Extraction")
	bool bHideOnExtraction = true;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health|Downed")
	float DownedBleedoutMaxTime = 45.0f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Health|Downed")
	float DownedWalkSpeed = 150.0f;
	
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Health|Downed")
	float BleedoutRemainingTimer = 0.0f;
	
	FTimerHandle BleedoutTimerHandle;
	FTimerHandle ExtractedHideTimerHandle;
	
	UFUNCTION()
	void OnRep_IsDowned();

	UFUNCTION()
	void OnRep_IsExtracted();

	void ApplyExtractedProtectionEffects(float HideDelay);
	void HideExtractedCharacterVisuals();
	
	void HandleBleedoutTick();

	// 彻底死亡回调
	virtual void Die(AActor* Killer);

	// 响应生命组件广播的 OnDeath 事件
	UFUNCTION()
	void HandleHealthComponentDeath();

	// 缓存当前是否处于 ALS Aiming(2) 战斗举枪态
	bool bIsCombatFacingActive = false;

	// ═══ 受击闪白与多播同步内部状态 ═══
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayHitFeedback(FVector DamageOrigin, bool bHasDamageOrigin, bool bShieldAbsorbedOnly, float Intensity);

	void EnsureFlashMaterialsCached();
	void UpdateHitFlash();
	void StopHitFlash();

	UPROPERTY(Transient)
	TArray<FLSCharacterFlashSlotParam> CachedFlashSlotParams;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> OverlayHitFlashMID = nullptr;

	bool bHasCachedFlashMaterials = false;
	bool bIsHitFlashing = false;
	double HitFlashStartTime = 0.0;
	double LastHitFeedbackTime = -10.0;
	double LastHitSoundTime = -10.0;
	FLinearColor ActiveHitFlashColor = FLinearColor::White;
	FTimerHandle HitFlashTimerHandle;
};