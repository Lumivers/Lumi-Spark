#include "Element/LSElementComponent.h"
#include "Core/LSEventBus.h"
#include "Combat/LSDamageCalculator.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Character.h"

ULSElementComponent::ULSElementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // 初始关闭 Tick，身上有元素才开启（极致性能）
	SetIsReplicatedByDefault(true);
}

void ULSElementComponent::BeginPlay()
{
	Super::BeginPlay();

	// 仅服务端仲裁元素附着与反应
	if (GetOwner() && GetOwner()->HasAuthority())
	{
		if (ULSEventBus* EventBus = ULSEventBus::Get(this))
		{
			EventBus->OnElementApplied.AddDynamic(this, &ULSElementComponent::HandleGlobalElementApplied);
		}
	}
}

void ULSElementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ULSElementComponent, ActiveAuras);
}

void ULSElementComponent::HandleGlobalElementApplied(AActor* Target, FGameplayTag ElementTag, ELSElementGauge Gauge)
{
	// 仅拦截打在自己身上的元素
	if (Target == GetOwner())
	{
		ApplyElement(nullptr, ElementTag, Gauge);
	}
}

void ULSElementComponent::ApplyElement(AActor* InstigatorActor, const FGameplayTag& IncomingElement, ELSElementGauge Gauge, bool bBypassICD)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (!IncomingElement.IsValid() || Gauge == ELSElementGauge::None) return;

	// 1. ICD 内置冷却拦截（按攻击者 + 元素类型独立追踪，高爆发重武器可传 bBypassICD 豁免）
	if (bApplyICD && !bBypassICD && !CheckAndUpdateICD(InstigatorActor, IncomingElement))
	{
		return;
	}

	float InitialGauge = 1.0f;
	float DecayRate = 0.1053f;
	ConvertGaugeData(Gauge, InitialGauge, DecayRate);

	// 风与岩不可附着为底元素：若身上无反应底，直接消散
	const bool bIsAnemo = (IncomingElement == LSTags::TAG_Element_Anemo);
	const bool bIsGeo = (IncomingElement == LSTags::TAG_Element_Geo);
	if ((bIsAnemo || bIsGeo) && ActiveAuras.Num() == 0)
	{
		return;
	}

	float RemainingIncomingGauge = InitialGauge;
	bool bTriggeredAnyReaction = false;

	// 2. 遍历现有附着池进行反应仲裁
	for (int32 i = ActiveAuras.Num() - 1; i >= 0; --i)
	{
		FLSElementAura& Aura = ActiveAuras[i];

		// 同属性元素刷新（取最大剩余寿命与量级）
		if (Aura.ElementTag == IncomingElement)
		{
			const float FreshAttachedGauge = InitialGauge * 0.8f;
			Aura.CurrentGauge = FMath::Max(Aura.CurrentGauge, FreshAttachedGauge);
			Aura.DecayRate = FMath::Max(Aura.DecayRate, DecayRate);
			RemainingIncomingGauge = 0.0f;
			break;
		}

		// 异属性反应仲裁
		bool bTriggeredThisAura = false;
		RemainingIncomingGauge = ArbitrateReaction(InstigatorActor, IncomingElement, RemainingIncomingGauge, Aura, bTriggeredThisAura);
		bTriggeredAnyReaction |= bTriggeredThisAura;

		// 底元素耗尽则移出附着池
		if (Aura.CurrentGauge <= 0.0f)
		{
			ActiveAuras.RemoveAt(i);
		}

		if (RemainingIncomingGauge <= 0.0f)
		{
			break;
		}
	}

	// 3. 若未触发反应且仍有元素量（且不是风/岩），则作为新底元素挂上；已触发反应时按规则决定是否阻止触发者反向残留
	const bool bCanAttachResidual = !(bConsumeTriggerOnReaction && bTriggeredAnyReaction);
	if (RemainingIncomingGauge > 0.0f && !bIsAnemo && !bIsGeo && bCanAttachResidual)
	{
		AttachNewAura(IncomingElement, RemainingIncomingGauge, DecayRate);
	}

	NotifyAuraChanged();
}

float ULSElementComponent::ArbitrateReaction(AActor* InstigatorActor, const FGameplayTag& Incoming, float IncomingGauge, FLSElementAura& TargetAura, bool& bOutTriggeredReaction)
{
	bOutTriggeredReaction = false;
	FGameplayTag ReactionTag;
	float ConsumptionRatio = 1.0f; // 触发者 1 单位消耗底元素多少单位

	// ═══ 黄金三角核心反应 ═══

	// 1. 融化 (Melt: 火 + 冰) —— 单体攻坚爆发，2.0x 暴击结算
	if ((Incoming == LSTags::TAG_Element_Pyro && TargetAura.ElementTag == LSTags::TAG_Element_Cryo) ||
		(Incoming == LSTags::TAG_Element_Cryo && TargetAura.ElementTag == LSTags::TAG_Element_Pyro))
	{
		ReactionTag = LSTags::TAG_Reaction_Melt;
		ConsumptionRatio = 1.0f;
	}
	// 2. 超载 (Overload: 火 + 雷) —— 范围清场爆破，产生范围爆炸与强力物理击退
	else if ((Incoming == LSTags::TAG_Element_Pyro && TargetAura.ElementTag == LSTags::TAG_Element_Electro) ||
			 (Incoming == LSTags::TAG_Element_Electro && TargetAura.ElementTag == LSTags::TAG_Element_Pyro))
	{
		ReactionTag = LSTags::TAG_Reaction_Overload;
		ConsumptionRatio = 1.0f;
		TriggerOverloadExplosion(InstigatorActor);
	}
	// 3. 超导 / 极性碎裂 (Superconduct: 冰 + 雷) —— 剥离护甲与易伤
	else if ((Incoming == LSTags::TAG_Element_Cryo && TargetAura.ElementTag == LSTags::TAG_Element_Electro) ||
			 (Incoming == LSTags::TAG_Element_Electro && TargetAura.ElementTag == LSTags::TAG_Element_Cryo))
	{
		ReactionTag = LSTags::TAG_Reaction_Superconduct;
		ConsumptionRatio = 1.0f;
	}
	// 4. 水系基础反应（兼容环境水雾）
	else if ((Incoming == LSTags::TAG_Element_Hydro && TargetAura.ElementTag == LSTags::TAG_Element_Pyro) ||
			 (Incoming == LSTags::TAG_Element_Pyro && TargetAura.ElementTag == LSTags::TAG_Element_Hydro))
	{
		ReactionTag = LSTags::TAG_Reaction_Vaporize;
		ConsumptionRatio = 1.0f;
	}
	else if ((Incoming == LSTags::TAG_Element_Hydro && TargetAura.ElementTag == LSTags::TAG_Element_Cryo) ||
			 (Incoming == LSTags::TAG_Element_Cryo && TargetAura.ElementTag == LSTags::TAG_Element_Hydro))
	{
		ReactionTag = LSTags::TAG_Reaction_Freeze;
		ConsumptionRatio = 1.0f;
	}
	else if ((Incoming == LSTags::TAG_Element_Hydro && TargetAura.ElementTag == LSTags::TAG_Element_Electro) ||
			 (Incoming == LSTags::TAG_Element_Electro && TargetAura.ElementTag == LSTags::TAG_Element_Hydro))
	{
		ReactionTag = LSTags::TAG_Reaction_ElectroCharged;
		ConsumptionRatio = 1.0f;
	}

	if (!ReactionTag.IsValid())
	{
		return IncomingGauge;
	}

	bOutTriggeredReaction = true;

	// 扣除底元素
	const float DepletedAura = IncomingGauge * ConsumptionRatio;
	TargetAura.CurrentGauge -= DepletedAura;

	const float RemainderIncoming = (TargetAura.CurrentGauge < 0.0f) ? (-TargetAura.CurrentGauge / ConsumptionRatio) : 0.0f;
	
	// 剧变反应伤害广播
	const float ReactionDamage = ULSDamageCalculator::CalculateTransformativeReactionDamage(ReactionTag, 90, 100.f, 0.1f, 0.0f);
	
	if (ULSEventBus* EventBus = ULSEventBus::Get(this))
	{
		EventBus->OnElementReactionTriggered.Broadcast(GetOwner(), ReactionTag, ReactionDamage, InstigatorActor);
	}
	OnReactionTriggered.Broadcast(ReactionTag, ReactionDamage, InstigatorActor, GetOwner());
	
	return RemainderIncoming;
}

void ULSElementComponent::AttachNewAura(const FGameplayTag& ElementTag, float InitialGauge, float DecayRate)
{
	FLSElementAura NewAura;
	NewAura.ElementTag = ElementTag;
	NewAura.InitialGauge = InitialGauge;
	NewAura.CurrentGauge = InitialGauge * 0.8f; // 扣除 20% 附着税
	NewAura.DecayRate = DecayRate;

	ActiveAuras.Add(NewAura);
	SetComponentTickEnabled(true); // 身上有元素，开启 Tick
}

void ULSElementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!GetOwner() || !GetOwner()->HasAuthority()) return;

	// 线性自然衰减（仅当有元素真正过期移出时才广播 NotifyAuraChanged，避免每帧无意义刷新 UI）
	bool bAuraListChanged = false;
	for (int32 i = ActiveAuras.Num() - 1; i >= 0; --i)
	{
		ActiveAuras[i].CurrentGauge -= ActiveAuras[i].DecayRate * DeltaTime;
		if (ActiveAuras[i].CurrentGauge <= 0.0f)
		{
			ActiveAuras.RemoveAt(i);
			bAuraListChanged = true;
		}
	}

	// 附着清空后自动关闭 Tick，彻底消除无元素时的 CPU 消耗
	if (ActiveAuras.Num() == 0)
	{
		SetComponentTickEnabled(false);
	}

	if (bAuraListChanged)
	{
		NotifyAuraChanged();
	}
}

bool ULSElementComponent::CheckAndUpdateICD(AActor* InstigatorActor, const FGameplayTag& IncomingElement)
{
	const FLSICDKey Key{ InstigatorActor ? InstigatorActor->GetUniqueID() : 0u, IncomingElement };
	const float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	const int32 SafeInterval = FMath::Max(1, ICDHitInterval);

	FLSICDEntry& Entry = ICDMap.FindOrAdd(Key);

	// 超过时间窗口，强制重置计数并允许附着
	if ((CurrentTime - Entry.LastApplyTime) >= ICDDuration)
	{
		Entry.LastApplyTime = CurrentTime;
		Entry.HitCount = 1;
		return true;
	}

	Entry.HitCount++;
	// 满 N 次命中重置周期并允许附着
	if (Entry.HitCount > SafeInterval)
	{
		Entry.HitCount = 1;
		Entry.LastApplyTime = CurrentTime;
		return true;
	}

	return false; // 处于 ICD 内，只造成直伤，不重复挂元素
}

void ULSElementComponent::ConvertGaugeData(ELSElementGauge Gauge, float& OutInitialGauge, float& OutDecayRate)
{
	switch (Gauge)
	{
	case ELSElementGauge::Light:      OutInitialGauge = 1.0f; OutDecayRate = 0.1053f; break; // 1U, 9.5s
	case ELSElementGauge::Heavy:      OutInitialGauge = 2.0f; OutDecayRate = 0.1667f; break; // 2U, 12s
	case ELSElementGauge::SuperHeavy: OutInitialGauge = 4.0f; OutDecayRate = 0.2353f; break; // 4U, 17s
	default:                          OutInitialGauge = 1.0f; OutDecayRate = 0.1053f; break;
	}
}

TArray<FGameplayTag> ULSElementComponent::GetActiveElementTags() const
{
	TArray<FGameplayTag> Tags;
	for (const FLSElementAura& Aura : ActiveAuras)
	{
		Tags.Add(Aura.ElementTag);
	}
	return Tags;
}

bool ULSElementComponent::HasElementAura(const FGameplayTag& ElementTag) const
{
	for (const FLSElementAura& Aura : ActiveAuras)
	{
		if (Aura.ElementTag == ElementTag) return true;
	}
	return false;
}

FGameplayTag ULSElementComponent::GetPrimaryAuraTag() const
{
	return (ActiveAuras.Num() > 0) ? ActiveAuras[0].ElementTag : FGameplayTag();
}

void ULSElementComponent::OnRep_ActiveAuras()
{
	NotifyAuraChanged();
}

void ULSElementComponent::NotifyAuraChanged()
{
	OnAuraChanged.Broadcast(GetActiveElementTags());
}

void ULSElementComponent::TriggerOverloadExplosion(AActor* InstigatorActor)
{
	if (!GetOwner() || !GetWorld()) return;

	const FVector Origin = GetOwner()->GetActorLocation();
	const float Radius = 400.0f;

	// 对角色施加击退冲量 (LaunchCharacter)
	if (ACharacter* Char = Cast<ACharacter>(GetOwner()))
	{
		FVector KnockbackDir = (Origin - (InstigatorActor ? InstigatorActor->GetActorLocation() : Origin)).GetSafeNormal();
		KnockbackDir.Z = 0.5f; // 略微向上抛起
		Char->LaunchCharacter(KnockbackDir * 600.0f, true, true);
	}
}