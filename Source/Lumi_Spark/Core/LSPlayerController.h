#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Core/LSInteractableInterface.h"
#include "LSPlayerController.generated.h"

//前向声明
class UInputMappingContext;
class UInputAction;
struct FInputActionValue;
class ALSCharacterBase;
class ULSBackpackComponent;
class ULSCorrosionComponent;

UCLASS()
class LUMI_SPARK_API ALSPlayerController : public APlayerController
{
	GENERATED_BODY()
	
public:
	ALSPlayerController();
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	
	//1，Input Mapping Context（输入映射上下文）配置
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Context")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Context")
	TObjectPtr<UInputMappingContext> UIModeMappingContext;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSubclassOf<UUserWidget> HUDWidgetClass;
	
	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> HUDWidgetInstance = nullptr;
	
	//2，角色核心3c移动与视角
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Move;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Look;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Jump;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Sprint;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Dash;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Crouch;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Zoom; // 滚轮缩放第三人称视角臂长 (Axis1D)
	
	//3，武器与射击战斗Input Actions
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Fire;   // 鼠标左键射击
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_ADS;    // 鼠标右键开镜
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Reload; // R 换弹
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> IA_SwitchToSlot1; // 1 键切主武器 (火步枪)
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> IA_SwitchToSlot2; // 2 键切副武器 (冰霰弹/手枪)
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> IA_SwitchToSlot3; // 3 键切战术槽
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> IA_CycleCharacter; // 滚轮切枪 (Axis1D)
	
	//4，角色机制
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_ThrowGrenade; // 3 键：水火冰雷元素手雷
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Skill;        // E 键：元素战技
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Burst;        // Q 键：元素爆发（大招）
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_SwitchCharacter; // Tab 键：双人小队即时切换
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TObjectPtr<UInputAction> IA_Interact;     // F 键：场景交互

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Action")
	TSubclassOf<class ALSGrenadeBase> DefaultGrenadeClass;
	
	//5.灵敏度参数
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Sensitivity")
	float BaseLookSensitivity = 1.0f;
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input|Sensitivity")
	float ADSSensitivityMultiplier = 0.6f;//开镜灵敏度衰减倍率

	// 开火按下瞬间是否强行瞬移对齐角色水平朝向（与 ALS 平滑转身混用容易产生回拉扯感，默认关闭交由 ALS Aiming 姿态自然跟随）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Input|Combat")
	bool bSnapCharacterYawOnFireStart = false;

	// 停火后保持举枪战斗姿态的缓冲时长（秒，避免半自动/霰弹枪单点松开左键后手臂立刻垂下抽搐）
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Input|Combat", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float FirePoseHoldDuration = 1.5f;

	//6，模式切换接口
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SwitchToGameInputMode();
	
	UFUNCTION(BlueprintCallable, Category = "Input")
	void SwitchToUIInputMode();

	// ═══ 独立可执行版流程控制（Esc 暂停 / 重开 / 退出） ═══
	UFUNCTION(BlueprintCallable, Category = "GameFlow")
	void TogglePauseMenu();

	UFUNCTION(BlueprintCallable, Category = "GameFlow")
	void SetPauseMenuOpen(bool bOpen);

	UFUNCTION(BlueprintPure, Category = "GameFlow")
	bool IsPauseMenuOpen() const { return bIsPauseMenuOpen; }

	UFUNCTION(BlueprintCallable, Category = "GameFlow")
	void RestartCurrentRaid();

	UFUNCTION(BlueprintCallable, Category = "GameFlow")
	void ReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "GameFlow")
	void QuitGameToDesktop();
	
	//服务端权威交互完成RPC
	UFUNCTION(Server, Reliable)
	void Server_CompleteInteract(AActor* TargetActor);
	
	UFUNCTION(BlueprintPure, Category = "Extraction")
	ULSBackpackComponent* GetBackpackComponent() const { return BackpackComponent; }
	
	// ═══ 搜打撤调试指令 ═══
	// 拾取物资 (LS.AddLoot Bearing / LS.AddLoot Tape / LS.AddLoot Record / LS.AddLoot Disc / LS.AddLoot Blueprint)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSAddLoot(const FString& LootType);
	
	// 升级背包阶位
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSUpgradeBackpack();
	
	// 在屏幕与日志打印当前全队背包与安全箱明细 (LS.PrintBackpack)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSPrintBackpack();
	
	// 模拟阵亡掉落 (LS.SimulateDeath)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSSimulateDeath();

	UFUNCTION(BlueprintPure, Category = "Extraction")
	ULSCorrosionComponent* GetCorrosionComponent() const { return CorrosionComponent; }
	
	// ═══ 阶段 9.1 侵蚀与处决调试指令 ═══
	// 手动增加侵蚀值（如 LS.AddCorrosion 50 或 LS.AddCorrosion 100 触发过载）
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSAddCorrosion(float Amount);
	
	// 立即使用净化针 (LS.UseInjector)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSUseInjector();
	
	// 打印侵蚀状态 (LS.PrintCorrosion)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSPrintCorrosion();
	
	// ═══ 撤离事件客户端 RPC ═══
	UFUNCTION(Client, Reliable)
	void Client_OnExtractionCountdownStarted(const FText& PointName, float Duration, int32 AliveEnemyCount, float PenaltySeconds);

	UFUNCTION(Client, Reliable)
	void Client_OnExtractionCountdownProgress(float Progress, float RemainingTime, int32 AliveEnemyCount, float PenaltySeconds);

	UFUNCTION(Client, Reliable)
	void Client_OnExtractionCountdownCanceled();

	UFUNCTION(Client, Reliable)
	void Client_OnExtractionSuccess(const FLSRaidReport& Report);

	UFUNCTION(Client, Reliable)
	void Client_OnRaidWiped();

	// 查询与标记该玩家是否已成功撤离（避免 GameMode 误判为团灭，并阻断重复撤离）
	UFUNCTION(BlueprintPure, Category = "Extraction")
	bool HasExtracted() const { return bHasExtracted; }

	void SetHasExtracted(bool bExtracted) { bHasExtracted = bExtracted; }

	// 服务端施加撤离成功后的无敌/退场保护（停火、免疫伤害、暂停侵蚀、离场隐身）
	void EnterExtractedState(bool bHidePawn = true, float HideDelay = 0.35f);

	// ═══ 撤离调试指令 ═══
	// 模拟成功撤离并根据战区难度结算 (控制台输入: LS.SimulateExtract Low / Medium / Hard / Extreme)
	UFUNCTION(Exec, Category = "Extraction|Debug")
	void LSSimulateExtract(const FString& HazardStr = TEXT("Medium"));
	
protected:
	//当前交互目标（由 ILSInteractableInterface 接口提供）
	TWeakObjectPtr<AActor> CurrentInteractTarget;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSBackpackComponent> BackpackComponent;
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Extraction", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<ULSCorrosionComponent> CorrosionComponent;
	
	//当前长按进度计时器与总时长
	float InteractTimer = 0.0f;
	float CurrentInteractDuration = 0.0f;
	
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void SetupInputComponent() override;
	
	//输入回调函数
	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJumpStarted();
	void HandleJumpCompleted();
	void HandleSprintStarted();
	void HandleSprintCompleted();
	void HandleDash();
	void HandleCrouchStarted();
	void HandleCrouchCompleted();
	
	void HandleFireStarted();
	void HandleFireCompleted();
	void HandleADSStarted();
	void HandleADSCompleted();
	void HandleReload();
	
	void HandleSkill();
	void HandleBurst();
	void HandleThrowGrenadeStarted();
	void HandleThrowGrenadeCompleted();
	void HandleSwitchCharacter();
	void HandleInteractStarted();
	void HandleInteractCompleted();
	
	void HandleSwitchToSlot1();
	void HandleSwitchToSlot2();
	void HandleSwitchToSlot3();
	void HandleCycleCharacter(const struct FInputActionValue& Value);
	void HandleTogglePauseKey();
	
	// 滚轮视角缩放
	void HandleZoom(const struct FInputActionValue& Value);
	void HandleZoomIn();
	void HandleZoomOut();

	// 战斗朝向集中仲裁更新（综合开火、瞄准与常态设置）
	void UpdateCombatFacing();

	// 停火举枪姿态保持期结束回调
	void HandleFirePoseHoldExpired();

	// 扫描准星前方可交互目标（先近身 Pawn 扇形，再补偿臂长后的摄像机 Visibility 视线，最后近身范围兜底）
	AActor* FindBestInteractableTarget(bool bRequireCanInteract = true, bool bAllowUnavailablePrompt = false) const;

	// 检查 DefaultMappingContext 是否已映射指定 InputAction（仅用于启动期诊断日志）
	bool IsInputActionMappedInDefaultContext(const UInputAction* Action) const;

	// 周期性扫描悬停交互物并刷新 HUD 交互提示
	void UpdateHoverInteractPrompt();

	// ─── 开发专属调试功能：一键生成测试敌人 ───
	UFUNCTION(BlueprintCallable, Category = "Development|Debug")
	void SpawnDebugEnemy();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Development|Debug")
	TSubclassOf<class ALSEnemyBase> DebugEnemyClass;

private:

	bool bIsAiming = false;
	bool bIsFiring = false;
	bool bHoldFireStance = false;
	FTimerHandle FirePoseHoldTimerHandle;

	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Extraction", meta = (AllowPrivateAccess = "true"))
	bool bHasExtracted = false;

	bool bIsPauseMenuOpen = false;
	bool bIsRaidEndedForPlayer = false;

	// 悬停交互提示节流与脏状态缓存（避免每帧重复向 HUD 派发相同提示）
	float InteractHoverScanAccumulator = 0.0f;
	float InteractHoverScanInterval = 0.1f;
	bool bLastInteractPromptVisible = false;
	FText LastInteractPromptText;
};