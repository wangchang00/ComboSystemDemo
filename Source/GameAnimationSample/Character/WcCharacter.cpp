#include "WcCharacter.h"

#include "GameAnimationSample/HitSystem/DamageShapeComponent.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "GameAnimationSample/HitSystem/DamageCalculateComponent.h"

AWcCharacter::AWcCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	DamageShapeComponent = CreateDefaultSubobject<UDamageShapeComponent>("DamageShapeComponent");
	DamageHitProcessComponent = CreateDefaultSubobject<UDamageHitProcessComponent>("DamageHitProcessComponent");
	DamageCaculateComponent = CreateDefaultSubobject<UDamageCalculateComponent>("DamageCaculateComponent");
	ASCComponent = CreateDefaultSubobject<UWcAscComponent>("ASCComponent");
	AttributeSet = CreateDefaultSubobject<UWcAttributeSet>("AttributeSet");
}

void AWcCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (ASCComponent)
	{
		ASCComponent->InitAbilityActorInfo(this, this);
		ASCComponent->AddAttributeSetSubobject(AttributeSet);
	}
}

UAbilitySystemComponent* AWcCharacter::GetAbilitySystemComponent() const
{
	return ASCComponent;
}
