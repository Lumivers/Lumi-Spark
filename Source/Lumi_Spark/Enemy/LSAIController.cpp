#include "LSAIController.h"
#include "LSEnemyBase.h"
#include "LSEnemyDataAsset.h"
#include "Character/LSCharacterBase.h"
#include "Combat/LSThreatComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISenseConfig_Damage.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

ALSAIController::ALSAIController()
{
	PrimaryActorTick.bCanEverTick = false;

	// 1. 初始化感知组件
	AIPerceptionComp = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComp"));
	SetPerceptionComponent(*AIPerceptionComp);

	// 2. 配置视觉 Sense
	SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
	SightConfig->SightRadius = SightRadius;
	SightConfig->LoseSightRadius = LoseSightRadius;
	SightConfig->PeripheralVisionAngleDegrees = SightAngle;
	SightConfig->SetMaxAge(5.0f);
	SightConfig->DetectionByAffiliation.bDetectEnemies = true;
	SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
	SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
	AIPerceptionComp->ConfigureSense(*SightConfig);

	// 3. 配置听觉 Sense (枪声)
	HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));
	HearingConfig->HearingRange = HearingRange;
	HearingConfig->SetMaxAge(3.0f);
	HearingConfig->DetectionByAffiliation.bDetectEnemies = true;
	HearingConfig->DetectionByAffiliation.bDetectNeutrals = true;
	HearingConfig->DetectionByAffiliation.bDetectFriendlies = true;
	AIPerceptionComp->ConfigureSense(*HearingConfig);

	// 4. 配置受击伤害 Sense
	DamageConfig = CreateDefaultSubobject<UAISenseConfig_Damage>(TEXT("DamageConfig"));
	DamageConfig->SetMaxAge(5.0f);
	AIPerceptionComp->ConfigureSense(*DamageConfig);

	AIPerceptionComp->SetDominantSense(SightConfig->GetSenseImplementation());
}

void ALSAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	ControlledEnemy = Cast<ALSEnemyBase>(InPawn);
	if (!ControlledEnemy.IsValid()) return;

	// 绑定感知更新回调
	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.AddDynamic(this, &ALSAIController::HandleTargetPerceptionUpdated);
	}

	// 启动数据资产中挂接的行为树
	if (ULSEnemyDataAsset* EnemyData = ControlledEnemy->GetEnemyDataAsset())
	{
		if (EnemyData->BehaviorTree)
		{
			RunBehaviorTree(EnemyData->BehaviorTree);
			if (Blackboard)
			{
				Blackboard->SetValueAsName(LSBlackboardKeys::AIState, FName(TEXT("Idle")));
			}
		}
	}
}

void ALSAIController::OnUnPossess()
{
	if (AIPerceptionComp)
	{
		AIPerceptionComp->OnTargetPerceptionUpdated.RemoveDynamic(this, &ALSAIController::HandleTargetPerceptionUpdated);
	}

	GetWorldTimerManager().ClearTimer(LoseSightTimerHandle);
	GetWorldTimerManager().ClearTimer(ChaseMonitorTimerHandle);
	CurrentChaseTarget = nullptr;
	Super::OnUnPossess();
}

void ALSAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
	Super::OnMoveCompleted(RequestID, Result);

	if (BrainComponent && BrainComponent->IsRunning())
	{
		return;
	}

	if (!ControlledEnemy.IsValid() || ControlledEnemy->IsDead() || !CurrentChaseTarget.IsValid())
	{
		return;
	}

	AActor* Target = CurrentChaseTarget.Get();
	if (Result.IsSuccess() && ControlledEnemy->CanAttackTarget(Target))
	{
		ControlledEnemy->TryStartAttack(Target);
		return;
	}

	TryLedgeDropTowardTarget(Target);
	// 不在 OnMoveCompleted 回调栈内同步重发 MoveToActor，交由 ChaseMonitorTimerHandle 下一周期异步续接，彻底杜绝 AIModule 同步重入栈溢出
}

void ALSAIController::HandleTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
	if (!Actor) return;

	if (Stimulus.WasSuccessfullySensed())
	{
		// 过滤友方怪物、已倒地或阵亡目标，避免误唤醒或重置失视计时
		if (!IsValidCombatTarget(Actor))
		{
			return;
		}

		// 清除脱失记忆计时
		GetWorldTimerManager().ClearTimer(LoseSightTimerHandle);

		// 记录感知最后已知坐标（若有黑板）
		if (Blackboard)
		{
			Blackboard->SetValueAsVector(LSBlackboardKeys::LastKnownLocation, Stimulus.StimulusLocation);
		}

		// 若之前没有目标，或被攻击/看到新威胁，重新评定最高仇恨目标并立即追击
		UpdateBestTarget();

		if (ControlledEnemy.IsValid())
		{
			ControlledEnemy->SetCombatMovementSpeed(true);
		}
	}
	else
	{
		// 目标丢失视野，启动 5.0 秒记忆倒计时
		if (Actor == GetTargetActor() || Actor == CurrentChaseTarget.Get())
		{
			GetWorldTimerManager().SetTimer(LoseSightTimerHandle, this, &ALSAIController::HandleLoseSightExpired, LoseSightDuration, false);
		}
	}
}

bool ALSAIController::IsValidCombatTarget(const AActor* Candidate) const
{
	if (!Candidate || Candidate == GetPawn() || Candidate->IsA<ALSEnemyBase>())
	{
		return false;
	}

	if (const ALSCharacterBase* LSChar = Cast<ALSCharacterBase>(Candidate))
	{
		return !LSChar->IsDead() && !LSChar->IsDowned() && !LSChar->IsExtracted();
	}

	return !Candidate->ActorHasTag(TEXT("State.Dead")) && !Candidate->ActorHasTag(TEXT("State.Downed")) && !Candidate->ActorHasTag(TEXT("State.Extracted"));
}

float ALSAIController::ComputeMoveAcceptanceRadius() const
{
	if (!ControlledEnemy.IsValid())
	{
		return 120.0f;
	}
	return FMath::Clamp(ControlledEnemy->GetPreferredAttackRange() * 0.65f, 60.0f, 140.0f);
}

void ALSAIController::UpdateBestTarget()
{
	AActor* BestTarget = nullptr;

	// 优先查询敌人的仇恨表组件 (ThreatComponent) 获取最高威胁目标
	if (ControlledEnemy.IsValid())
	{
		if (ULSThreatComponent* ThreatComp = ControlledEnemy->GetThreatComponent())
		{
			AActor* ThreatTarget = ThreatComp->GetHighestThreatTarget();
			if (IsValidCombatTarget(ThreatTarget))
			{
				BestTarget = ThreatTarget;
			}
		}
	}

	// 若仇恨表无有效目标，则从感知已看到的合法敌对目标列表中挑选最近者
	if (!BestTarget && AIPerceptionComp && SightConfig)
	{
		TArray<AActor*> PerceivedActors;
		AIPerceptionComp->GetCurrentlyPerceivedActors(SightConfig->GetSenseImplementation(), PerceivedActors);

		float ClosestDistSq = MAX_FLT;
		const FVector MyLoc = ControlledEnemy.IsValid() ? ControlledEnemy->GetActorLocation() : FVector::ZeroVector;

		for (AActor* Perceived : PerceivedActors)
		{
			if (IsValidCombatTarget(Perceived))
			{
				const float DistSq = FVector::DistSquared(MyLoc, Perceived->GetActorLocation());
				if (DistSq < ClosestDistSq)
				{
					ClosestDistSq = DistSq;
					BestTarget = Perceived;
				}
			}
		}
	}

	if (BestTarget)
	{
		ApplyCombatTarget(BestTarget);
	}
}

void ALSAIController::ForceAggroTarget(AActor* Target)
{
	if (!IsValidCombatTarget(Target))
	{
		return;
	}

	if (ControlledEnemy.IsValid())
	{
		if (ULSThreatComponent* ThreatComp = ControlledEnemy->GetThreatComponent())
		{
			ThreatComp->AddThreatFromDamage(Target, 10.0f, false);
		}
	}

	ApplyCombatTarget(Target);
}

void ALSAIController::ApplyCombatTarget(AActor* Target)
{
	if (!IsValidCombatTarget(Target))
	{
		return;
	}

	// 1. 视线焦点对准目标（转头/举枪朝向玩家）
	SetFocus(Target);

	// 2. 写入黑板（若黑板已初始化）
	if (Blackboard)
	{
		Blackboard->SetValueAsObject(LSBlackboardKeys::TargetActor, Target);
		Blackboard->SetValueAsName(LSBlackboardKeys::AIState, FName(TEXT("Combat")));

		if (ControlledEnemy.IsValid())
		{
			const float Dist = FVector::Dist(ControlledEnemy->GetActorLocation(), Target->GetActorLocation());
			Blackboard->SetValueAsFloat(LSBlackboardKeys::DistanceToTarget, Dist);
		}
	}

	// 3. 驱动敌人切换至战斗跑步移速
	if (ControlledEnemy.IsValid())
	{
		ControlledEnemy->SetCombatMovementSpeed(true);
	}

	// 4. 原生战术行为兜底：若未挂接/未运行行为树，直接驱动追击并在进入攻击距离时出招
	if (!BrainComponent || !BrainComponent->IsRunning())
	{
		CurrentChaseTarget = Target;

		if (ControlledEnemy.IsValid())
		{
			if (ControlledEnemy->CanAttackTarget(Target))
			{
				StopMovement();
				ControlledEnemy->TryStartAttack(Target);
			}
			else if (!ControlledEnemy->IsAttackInProgress())
			{
				MoveToActor(Target, ComputeMoveAcceptanceRadius());
			}
		}

		if (!GetWorldTimerManager().IsTimerActive(ChaseMonitorTimerHandle))
		{
			GetWorldTimerManager().SetTimer(
				ChaseMonitorTimerHandle,
				this,
				&ALSAIController::HandleChaseMonitorTick,
				FMath::Max(0.05f, ChaseMonitorInterval),
				true
			);
		}
	}
}

void ALSAIController::HandleChaseMonitorTick()
{
	if (!ControlledEnemy.IsValid() || ControlledEnemy->IsDead())
	{
		GetWorldTimerManager().ClearTimer(ChaseMonitorTimerHandle);
		return;
	}

	if (BrainComponent && BrainComponent->IsRunning())
	{
		GetWorldTimerManager().ClearTimer(ChaseMonitorTimerHandle);
		return;
	}

	if (!CurrentChaseTarget.IsValid() || !IsValidCombatTarget(CurrentChaseTarget.Get()))
	{
		CurrentChaseTarget = nullptr;
		ClearFocus(EAIFocusPriority::Gameplay);
		StopMovement();
		UpdateBestTarget();
		if (!CurrentChaseTarget.IsValid())
		{
			GetWorldTimerManager().ClearTimer(ChaseMonitorTimerHandle);
			ControlledEnemy->SetCombatMovementSpeed(false);
		}
		return;
	}

	AActor* Target = CurrentChaseTarget.Get();

	// 正在蓄力前摇、前扑出招或硬直期间：保持注视并暂停寻路移动，避免与攻击动作打架
	if (ControlledEnemy->IsAttackInProgress())
	{
		SetFocus(Target);
		if (GetMoveStatus() != EPathFollowingStatus::Idle)
		{
			StopMovement();
		}
		return;
	}

	// 进入攻击条件范围：立即停步起手出招
	if (ControlledEnemy->CanAttackTarget(Target))
	{
		StopMovement();
		ControlledEnemy->TryStartAttack(Target);
		return;
	}

	if (TryLedgeDropTowardTarget(Target))
	{
		return;
	}

	// 落地或停滞后自动续接寻路，避免跳过平台后停在地面原地发呆
	if (GetMoveStatus() == EPathFollowingStatus::Idle)
	{
		const float AcceptanceRadius = ComputeMoveAcceptanceRadius();
		if (const UCharacterMovementComponent* MoveComp = ControlledEnemy->GetCharacterMovement())
		{
			if (MoveComp->IsMovingOnGround() &&
				FVector::DistSquared2D(ControlledEnemy->GetActorLocation(), Target->GetActorLocation()) > FMath::Square(AcceptanceRadius + 30.0f))
			{
				MoveToActor(Target, AcceptanceRadius);
			}
		}
	}
}

bool ALSAIController::TryLedgeDropTowardTarget(AActor* Target)
{
	UWorld* World = GetWorld();
	if (!World || !Target || !ControlledEnemy.IsValid() || ControlledEnemy->IsDead() || ControlledEnemy->IsAttackInProgress())
	{
		return false;
	}

	UCharacterMovementComponent* MoveComp = ControlledEnemy->GetCharacterMovement();
	if (!MoveComp || !MoveComp->IsMovingOnGround())
	{
		return false;
	}

	const double Now = World->GetTimeSeconds();
	if ((Now - LastLedgeDropTime) < 1.5)
	{
		return false;
	}

	const FVector EnemyLoc = ControlledEnemy->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();

	// 仅在敌人明显高于目标（> 60cm）且水平距离未贴近时考虑跳台脱困
	if ((EnemyLoc.Z - TargetLoc.Z) <= 60.0f)
	{
		return false;
	}

	const FVector Delta2D(TargetLoc.X - EnemyLoc.X, TargetLoc.Y - EnemyLoc.Y, 0.0f);
	if (Delta2D.SizeSquared() <= FMath::Square(140.0f))
	{
		return false;
	}

	// 只有当 NavMesh 路径本身断开（Partial/无效）时才跃下；若有斜坡通路则优先正常走斜坡
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		if (UNavigationPath* NavPath = NavSys->FindPathToActorSynchronously(World, EnemyLoc, Target))
		{
			if (NavPath->IsValid() && !NavPath->IsPartial())
			{
				return false;
			}
		}
	}

	const FVector Dir2D = Delta2D.GetSafeNormal();
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(ControlledEnemy.Get());
	QueryParams.AddIgnoredActor(Target);

	// 1. 前方胸口高度无实体墙阻挡
	FHitResult ForwardHit;
	const FVector ForwardProbeEnd = EnemyLoc + Dir2D * 115.0f;
	if (World->LineTraceSingleByChannel(ForwardHit, EnemyLoc, ForwardProbeEnd, ECC_Visibility, QueryParams))
	{
		return false;
	}

	// 2. 前方地面存在明显落差（确认已抵达高台边缘且下方有可着陆地面）
	FHitResult GroundHit;
	const FVector DownEnd = ForwardProbeEnd - FVector(0.0f, 0.0f, 800.0f);
	if (!World->LineTraceSingleByChannel(GroundHit, ForwardProbeEnd, DownEnd, ECC_Visibility, QueryParams))
	{
		return false;
	}

	if (GroundHit.ImpactPoint.Z >= EnemyLoc.Z - 45.0f)
	{
		return false;
	}

	// 必须先写入冷却时间戳再调用 StopMovement()，因为 StopMovement 会同步触发 OnMoveCompleted 回调
	LastLedgeDropTime = Now;
	if (GetMoveStatus() != EPathFollowingStatus::Idle)
	{
		StopMovement();
	}

	const FVector LaunchVelocity = Dir2D * 420.0f + FVector(0.0f, 0.0f, 220.0f);
	ControlledEnemy->LaunchCharacter(LaunchVelocity, true, true);

	UE_LOG(LogTemp, Log, TEXT("[AI脱困] %s 处于高台断层边缘 (高差 %.0fcm)，主动跃下追击 %s"),
		*ControlledEnemy->GetName(), EnemyLoc.Z - TargetLoc.Z, *Target->GetName());
	return true;
}

void ALSAIController::HandleLoseSightExpired()
{
	GetWorldTimerManager().ClearTimer(ChaseMonitorTimerHandle);
	CurrentChaseTarget = nullptr;
	ClearFocus(EAIFocusPriority::Gameplay);
	StopMovement();

	if (Blackboard)
	{
		// 5 秒过去依然未看到玩家，放弃锁定并降级为警戒搜寻
		Blackboard->ClearValue(LSBlackboardKeys::TargetActor);
		Blackboard->SetValueAsName(LSBlackboardKeys::AIState, FName(TEXT("Alert")));
	}

	if (ControlledEnemy.IsValid())
	{
		ControlledEnemy->SetCombatMovementSpeed(false);
	}
}

AActor* ALSAIController::GetTargetActor() const
{
	if (Blackboard)
	{
		return Cast<AActor>(Blackboard->GetValueAsObject(LSBlackboardKeys::TargetActor));
	}
	return GetFocusActor();
}