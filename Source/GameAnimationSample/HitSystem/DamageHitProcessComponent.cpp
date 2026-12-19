#include "DamageHitProcessComponent.h"
#include "DamageCalculateComponent.h"
#include "GameFramework/Actor.h"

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
	if (!IsValid(Target) || !Target->HasAuthority() || !Target->CanBeDamaged() ||
		bInvulnerable || Context.Attacker == Target || Context.Hit.GetActor() != Target)
	{
		return 0.f;
	}

	auto* Calculator = Target->FindComponentByClass<UDamageCalculateComponent>();
	if (!IsValid(Calculator) || !PrepareHit(Context) || !IsValid(Target))
	{
		return 0.f;
	}

	OnHitReaction.Broadcast(Context);
	return IsValid(Target) && IsValid(Calculator) ? Calculator->ResolveDamage(Context) : 0.f;
}
