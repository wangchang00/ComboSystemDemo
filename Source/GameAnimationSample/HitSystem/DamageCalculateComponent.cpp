#include "DamageCalculateComponent.h"

#include "AbilitySystemBlueprintLibrary.h"
#include "GameAnimationSample/GAS/WcAttributeSet.h"
#include "Kismet/GameplayStatics.h"

float UDamageCalculateComponent::CalculateDamage_Implementation(const FDamageHitContext& Context) const
{
	return FMath::Max(0.f, Context.BaseDamage * FMath::Max(0.f, Context.DamageMultiplier) - FMath::Max(0.f, Armor));
}

float UDamageCalculateComponent::ResolveDamage(const FDamageHitContext& Context)
{
	const float Amount = CalculateDamage(Context);
	AActor* Target = GetOwner();
	if (!FMath::IsFinite(Amount) || Amount <= 0.f || !IsValid(Target))
	{
		return 0.f;
	}

	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	const FGameplayAttribute Health = UWcAttributeSet::GetHealthAttribute();
	if (ASC && ASC->HasAttributeSetForAttribute(Health))
	{
		const float Applied = FMath::Clamp(ASC->GetNumericAttributeBase(Health), 0.f, Amount);
		if (Applied > 0.f)
		{
			ASC->ApplyModToAttribute(Health, EGameplayModOp::Additive, -Applied);
		}
		return Applied;
	}

	AActor* Source = Context.Attacker;
	return UGameplayStatics::ApplyPointDamage(Target, Amount, (Context.Hit.TraceEnd - Context.Hit.TraceStart).GetSafeNormal(),
		Context.Hit, IsValid(Source) ? Source->GetInstigatorController() : nullptr, Source, nullptr);
}
