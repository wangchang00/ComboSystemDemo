#include "ComboCondition_InputDirection.h"

#include "../../Character/WcPlayerCharacter.h"

bool UComboCondition_InputDirection::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	if (!IsValid(Owner)) return false;
	const FVector Input = Owner->GetLastMovementInputVector();
	if (Input.SizeSquared2D() <= FMath::Square(DeadZone))
	{
		return Direction == EComboInputDirection::Neutral;
	}

	const FVector Local = FRotator(0, Owner->GetActorRotation().Yaw, 0).UnrotateVector(Input);
	if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
	{
		return Direction == (Local.X > 0 ? EComboInputDirection::Forward : EComboInputDirection::Backward);
	}
	return Direction == (Local.Y > 0 ? EComboInputDirection::Right : EComboInputDirection::Left);
}
