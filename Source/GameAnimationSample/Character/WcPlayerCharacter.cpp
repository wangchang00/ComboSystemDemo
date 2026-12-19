#include "WcPlayerCharacter.h"

#include "EnhancedInputComponent.h"

AWcPlayerCharacter::AWcPlayerCharacter()
{
	InputManagerComp = CreateDefaultSubobject<UPlayerInputManagerComp>("InputComponent");
	ComboSystemComponent = CreateDefaultSubobject<UComboSystemComponent>("ComboSystemComponent");
}

void AWcPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		InputManagerComp->InitPlayerInputSetUp(Input);
	}
}
