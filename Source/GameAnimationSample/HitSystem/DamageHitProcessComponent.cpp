#include "DamageHitProcessComponent.h"
#include "DamageCalculateComponent.h"
#include "Animation/AnimMontage.h"
#include "PlayMontageCallbackProxy.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Data/CharacterAnimationConfig.h"
#include "GameAnimationSample/Debug/HitObservation.h"

UDamageHitProcessComponent::UDamageHitProcessComponent()
{
	SetIsReplicatedByDefault(true);
}

bool UDamageHitProcessComponent::PrepareHit_Implementation(FDamageHitContext& Context)
{
	if (bBlocking)
	{
		Context.DamageMultiplier *= FMath::Clamp(BlockMultiplier, 0.f, 1.f);
	}
	return true;
}

float UDamageHitProcessComponent::ProcessHit(FDamageHitContext Context)
{
	AActor* Target = GetOwner();
	if (!IsValid(Target) || !Target->HasAuthority())
	{
		return 0.f;
	}

#if WITH_EDITOR
	auto& Observer = FHitObservation::Begin;
	auto Complete = Observer.IsBound() ? Observer.Execute(*this, Context) : FHitObservation::FCompletion{};
#endif
	const FResolution Result = ResolveHit(Target, Context);
#if WITH_EDITOR
	if (Complete)
	{
		Complete(Result.Outcome, Result.Applied, Result.Direction);
	}
#endif
	return Result.Applied;
}

UDamageHitProcessComponent::FResolution UDamageHitProcessComponent::ResolveHit(AActor* Target, FDamageHitContext& Context)
{
	if (bInvulnerable)
	{
		return { EHitOutcome::Invulnerable };
	}
	if (Context.Attacker == Target)
	{
		return { EHitOutcome::SelfHit };
	}
	if (Context.Hit.GetActor() != Target)
	{
		return { EHitOutcome::InvalidTarget };
	}

	if (!Context.HitEffectId.IsNone())
	{
		UGameInstance* Instance = Target->GetGameInstance();
		auto* Tables = Instance ? Instance->GetSubsystem<UDataTableManager>() : nullptr;
		FHitEffectTableRow Effect;
		if (!Tables || !Tables->GetHitEffectRow(Context.HitEffectId, Effect))
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: missing hit effect '%s'"), *GetPathName(), *Context.HitEffectId.ToString());
			return { EHitOutcome::MissingEffect };
		}
		Context.BaseDamage = Effect.Damage;
		Context.Impact = Effect.Impact;
	}

	AWcCharacter* WcTarget = Cast<AWcCharacter>(Target);
	UDamageCalculateComponent* Calculator = WcTarget->DamageCaculateComponent;
	if (!IsValid(Calculator))
	{
		return { EHitOutcome::MissingCalculator };
	}
	if (!PrepareHit(Context) || !IsValid(Target))
	{
		return { EHitOutcome::Rejected };
	}

	const EHitReactionDirection Direction = GetHitDirection(Context);
	OnHitReaction.Broadcast(Context);
	const float Applied = IsValid(Target) && IsValid(Calculator) ? Calculator->ResolveDamage(Context) : 0.f;
	const AWcCharacter* Character = Cast<AWcCharacter>(Target);
	if (Applied > 0.f && IsValid(this) && IsValid(Character) &&
		Character->AttributeSet && Character->AttributeSet->GetHealth() > 0.f)
	{
		MulticastPlayHitReaction(Direction, Context.Impact);
	}
	return { EHitOutcome::Resolved, Applied, Direction };
}

EHitReactionDirection UDamageHitProcessComponent::GetHitDirection(const FDamageHitContext& Context) const
{
	const AActor* Target = GetOwner();
	if (!IsValid(Target))
	{
		return EHitReactionDirection::Front;
	}
	FVector ToSource = IsValid(Context.Attacker)
		? Context.Attacker->GetActorLocation() - Target->GetActorLocation() : FVector::ZeroVector;
	if (ToSource.SizeSquared2D() < UE_SMALL_NUMBER)
	{
		ToSource = Context.Hit.TraceStart - Context.Hit.TraceEnd;
	}
	if (ToSource.SizeSquared2D() < UE_SMALL_NUMBER)
	{
		ToSource = Context.Hit.ImpactNormal;
	}

	const FVector Local = FRotator(0.f, Target->GetActorRotation().Yaw, 0.f).UnrotateVector(ToSource);
	if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
	{
		return Local.X >= 0.f ? EHitReactionDirection::Front : EHitReactionDirection::Back;
	}
	return Local.Y >= 0.f ? EHitReactionDirection::Right : EHitReactionDirection::Left;
}

void UDamageHitProcessComponent::MulticastPlayHitReaction_Implementation(EHitReactionDirection Direction, EHitImpact Impact)
{
	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Character))
	{
		return;
	}

	const UCharacterAnimationConfig* Config = Character->GetAnimationConfig();
	const auto* Hits = Config ? Config->HitReactionsByImpact.Find(Impact) : nullptr;
	UAnimMontage* Montage = nullptr;
	if (Hits)
	{
		switch (Direction)
		{
		case EHitReactionDirection::Front: Montage = Hits->Front; break;
		case EHitReactionDirection::Back: Montage = Hits->Back; break;
		case EHitReactionDirection::Left: Montage = Hits->Left; break;
		case EHitReactionDirection::Right: Montage = Hits->Right; break;
		}
	}

	USkeletalMeshComponent* Mesh = Character->GetMesh();
#if WITH_EDITOR
	FHitObservation::Reaction.ExecuteIfBound(*this, Hits, Montage, Config != nullptr);
#endif
	if (IsValid(Montage) && IsValid(Mesh) && Mesh->GetAnimInstance())
	{
		HitMontageProxy = UPlayMontageCallbackProxy::CreateProxyObjectForPlayMontage(
			Mesh, Montage, 1.f, 0.f, NAME_None, /*bShouldStopAllMontages=*/false);
	}
}
