#include "DamageHitProcessComponent.h"
#include "BackForceComponent.h"
#include "DamageCalculateComponent.h"
#include "Animation/AnimMontage.h"
#include "PlayMontageCallbackProxy.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Data/CharacterAnimationConfig.h"
#include "GameAnimationSample/Debug/HitObservation.h"
#include "GameAnimationSample/SFX/CharacterSFXComponent.h"
#include "GameAnimationSample/VFX/CharacterVFXComponent.h"
#include "GameAnimationSample/TimeDilation/WcTimeDilationSubsystem.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"

UDamageHitProcessComponent::UDamageHitProcessComponent()
{
	SetIsReplicatedByDefault(true);
}

bool UDamageHitProcessComponent::PrepareHit_Implementation(FDamageHitContext& Context)
{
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

	// PrepareHit can modify the context. Keep the ID of the row actually resolved.
	const FName ResolvedEffectId = Context.HitEffectId;
	FHitEffectTableRow Effect;
	if (!ResolveHitEffect(Context, Effect))
	{
		return { EHitOutcome::MissingEffect };
	}

	AWcCharacter* WcTarget = Cast<AWcCharacter>(Target);
	UDamageCalculateComponent* Calculator = WcTarget ? WcTarget->DamageCaculateComponent.Get() : nullptr;
	if (!IsValid(Calculator))
	{
		return { EHitOutcome::MissingCalculator };
	}
	if (!PrepareHit(Context) || !IsValid(Target))
	{
		return { EHitOutcome::Rejected };
	}

	// Capture both directions before callbacks can move either actor.
	const EHitReactionDirection Direction = GetHitDirection(Context);
	const FVector PushDirection = IsValid(Context.Attacker)
		? Target->GetActorLocation() - Context.Attacker->GetActorLocation()
		: FVector::ZeroVector;

	// Accepted contacts also include fully absorbed and lethal hits.
	ApplyHitTimeDilation(Effect, Context.Attacker);

	if (Effect.HasHitEffects())
	{
		const FVector Normal = Context.Hit.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER, (-PushDirection).GetSafeNormal());
		MulticastPlayHitEffects(ResolvedEffectId, Context.Hit.ImpactPoint, Normal);
	}

	OnHitReaction.Broadcast(Context);
	const float Applied = IsValid(Target) && IsValid(Calculator) ? Calculator->ResolveDamage(Context) : 0.f;

	if (Applied > 0.f && IsValid(this) && IsValid(WcTarget) &&
		WcTarget->AttributeSet && WcTarget->AttributeSet->GetHealth() > 0.f)
	{
		ApplyBackForce(Effect, PushDirection);
		MulticastPlayHitReaction(Direction, Context.Impact);
	}
	return { EHitOutcome::Resolved, Applied, Direction };
}

bool UDamageHitProcessComponent::ResolveHitEffect(FDamageHitContext& Context, FHitEffectTableRow& Effect) const
{
	if (Context.HitEffectId.IsNone())
	{
		return true;
	}

	UGameInstance* Instance = GetOwner()->GetGameInstance();
	auto* Tables = Instance ? Instance->GetSubsystem<UDataTableManager>() : nullptr;
	if (!Tables || !Tables->GetHitEffectRow(Context.HitEffectId, Effect))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing hit effect '%s'"), *GetPathName(), *Context.HitEffectId.ToString());
		return false;
	}
	Context.BaseDamage = Effect.Damage;
	Context.Impact = Effect.Impact;
	return true;
}

void UDamageHitProcessComponent::ApplyHitTimeDilation(const FHitEffectTableRow& Effect, AActor* Attacker) const
{
	if (Effect.HitTimeDilations.IsEmpty())
	{
		return;
	}

	auto* System = UWorld::GetSubsystem<UWcTimeDilationSubsystem>(GetWorld());
	if (!System)
	{
		return;
	}

	AActor* Target = GetOwner();
	for (const FHitTimeDilationEntry& Entry : Effect.HitTimeDilations)
	{
		Entry.Apply(*System, Attacker, Target);
	}
}

void UDamageHitProcessComponent::ApplyBackForce(const FHitEffectTableRow& Effect, const FVector& Direction)
{
	AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (!Effect.bEnableBackForce || !IsValid(Character) || !IsValid(Character->BackForceComponent))
	{
		return;
	}
	const FVector HorizontalDirection = Direction.GetSafeNormal2D();
	if (!HorizontalDirection.IsZero())
	{
		Character->BackForceComponent->StartBackForce(FBackForceConfig(Effect.BackForce, HorizontalDirection));
	}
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

void UDamageHitProcessComponent::MulticastPlayHitEffects_Implementation(FName HitEffectId,
	FVector_NetQuantize10 ImpactPoint, FVector_NetQuantizeNormal ImpactNormal)
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(GetOwner()))
	{
		return;
	}

	UGameInstance* Instance = GetOwner()->GetGameInstance();
	auto* Tables = Instance ? Instance->GetSubsystem<UDataTableManager>() : nullptr;
	const auto* Row = Tables ? Tables->FindRow<FHitEffectTableRow>(EGameTable::HitEffect, HitEffectId) : nullptr;
	if (!Row)
	{
		return;
	}

	PlayHitEffects(*Row, FTransform(ImpactNormal.Rotation(), ImpactPoint));
}

void UDamageHitProcessComponent::PlayHitEffects(const FHitEffectTableRow& Effect, const FTransform& ImpactTransform) const
{
	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (!IsValid(Character)) return;

	if (IsValid(Character->VFXComponent))
	{
		for (const FHitVFXEntry& Entry : Effect.HitVFXs)
		{
			if (IsValid(Entry.System))
			{
				Character->VFXComponent->PlayEffectAtLocation(Entry.System,
					Entry.RelativeTransform * ImpactTransform, NAME_None, Entry.Duration);
			}
		}
	}

	if (IsValid(Character->SFXComponent))
	{
		for (const FHitSFXEntry& Entry : Effect.HitSFXs)
		{
			if (!Entry.CanPlay()) continue;
			Character->SFXComponent->PlaySoundAtLocation(Entry.Sound, Entry.RelativeTransform * ImpactTransform,
				NAME_None, Entry.Duration, Entry.VolumeMultiplier, Entry.PitchMultiplier);
		}
	}
}

void UDamageHitProcessComponent::MulticastPlayHitReaction_Implementation(EHitReactionDirection Direction, EHitImpact Impact)
{
	const AWcCharacter* Character = Cast<AWcCharacter>(GetOwner());
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Character))
	{
		return;
	}

	PlayHitReaction(*Character, Direction, Impact);
}

void UDamageHitProcessComponent::PlayHitReaction(const AWcCharacter& Character, EHitReactionDirection Direction, EHitImpact Impact)
{
	const UCharacterAnimationConfig* Config = Character.GetAnimationConfig();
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

	USkeletalMeshComponent* Mesh = Character.GetMesh();
#if WITH_EDITOR
	FHitObservation::Reaction.ExecuteIfBound(*this, Hits, Montage, Config != nullptr);
#endif
	if (IsValid(Montage) && IsValid(Mesh) && Mesh->GetAnimInstance())
	{
		HitMontageProxy = UPlayMontageCallbackProxy::CreateProxyObjectForPlayMontage(
			Mesh, Montage, 1.f, 0.f, NAME_None, /*bShouldStopAllMontages=*/false);
	}
}
