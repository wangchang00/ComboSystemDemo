#include "ComboCondition_IsInAir.h"

#include "../../Character/WcPlayerCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

bool UComboCondition_IsInAir::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	const auto* Movement = IsValid(Owner) ? Owner->GetCharacterMovement() : nullptr;
	return IsValid(Movement) && (bInAir ? Movement->IsFalling() : Movement->IsMovingOnGround());
}
