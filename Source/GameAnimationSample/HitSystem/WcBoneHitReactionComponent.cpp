#include "WcBoneHitReactionComponent.h"

#include "DamageHitProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionConfig.h"
#include "GameAnimationSample/Character/WcCharacter.h"

UWcBoneHitReactionComponent::UWcBoneHitReactionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	bAutoActivate = true;
}

void UWcBoneHitReactionComponent::BeginPlay()
{
	Super::BeginPlay();
	SetComponentTickEnabled(false);
	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (Character && IsValid(Character->DamageHitProcessComponent))
	{
		HitProcessor = Character->DamageHitProcessComponent;
		HitProcessor->OnHitReaction.AddUniqueDynamic(this, &ThisClass::HandleHit);
	}
}

void UWcBoneHitReactionComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HitProcessor.IsValid())
	{
		HitProcessor->OnHitReaction.RemoveDynamic(this, &ThisClass::HandleHit);
	}
	HitProcessor.Reset();
	ResetReactions();
	Super::EndPlay(Reason);
}

const UWcBoneHitReactionConfig& UWcBoneHitReactionComponent::GetConfig() const
{
	return IsValid(Config) ? *Config : *GetDefault<UWcBoneHitReactionConfig>();
}

double UWcBoneHitReactionComponent::UpdateReactionTime()
{
	// 世界时间已包含全局时缓。同帧命中、Tick 和动画采样只推进一次。
	const double Now = GetWorld()->GetTimeSeconds();
	if (LastWorldTime >= 0.0 && Now > LastWorldTime)
	{
		const float Scale = bUseWorldTime ? 1.f : FMath::Max(0.f, GetOwner()->CustomTimeDilation);
		ReactionTime += (Now - LastWorldTime) * Scale;
	}
	LastWorldTime = Now;
	return ReactionTime;
}

void UWcBoneHitReactionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// 动画因不可见或更新频率优化而跳帧时，仍逐帧记录角色时缓的变化。
	if (!Caculate.HasPendingImpulses(UpdateReactionTime()))
	{
		ResetReactions();
	}
}

void UWcBoneHitReactionComponent::HandleHit(const FDamageHitContext& Context)
{
	if (!IsActive() || Context.Hit.BoneName.IsNone())
	{
		return;
	}

	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (!IsValid(Character) || !IsValid(Character->GetMesh()) || !GetWorld())
	{
		return;
	}

	const double Time = UpdateReactionTime();
	Caculate.AddHit(*Character->GetMesh(), GetConfig(), Context.Hit.BoneName, Context.Hit.ImpactPoint,
		FWcBoneHitReactionCaculate::GetAttackDirection(Context, *Character), Context.Impact, Time);
	if (Caculate.HasPendingImpulses(Time))
	{
		SetComponentTickEnabled(true);
	}
	else
	{
		ResetReactions();
	}
}

void UWcBoneHitReactionComponent::GetPoseSnapshot(FWcBoneHitRotations& OutRotations)
{
	check(IsInGameThread());
	if (!IsActive() || LastWorldTime < 0.0 || !GetWorld())
	{
		OutRotations.Reset();
		return;
	}
	Caculate.Sample(UpdateReactionTime(), GetConfig().MaxBoneAngle, OutRotations);
}

void UWcBoneHitReactionComponent::ResetReactions()
{
	Caculate.Reset();
	SetComponentTickEnabled(false);
	LastWorldTime = -1.0;
	ReactionTime = 0.0;
}
