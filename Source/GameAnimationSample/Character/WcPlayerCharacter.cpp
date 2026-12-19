#include "WcPlayerCharacter.h"

#include "EnhancedInputComponent.h"
#include "GameAnimationSample/Data/CharacterAnimationConfig.h"

AWcPlayerCharacter::AWcPlayerCharacter()
{
	InputManagerComp = CreateDefaultSubobject<UPlayerInputManagerComp>("InputComponent");
	ComboSystemComponent = CreateDefaultSubobject<UComboSystemComponent>("ComboSystemComponent");
}

UCharacterAnimationConfig* AWcPlayerCharacter::GetAnimationConfig() const
{
	return AnimationConfig;
}

void AWcPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		InputManagerComp->InitPlayerInputSetUp(Input);
	}
}
