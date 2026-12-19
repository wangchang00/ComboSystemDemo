#include "ComboCondition_ComboCount.h"

#include "../../Character/WcPlayerCharacter.h"

bool UComboCondition_ComboCount::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	const auto* Combo = IsValid(Owner) ? Owner->GetComboSystemComponent() : nullptr;
	return IsValid(Combo) && Combo->GetComboCount() >= Minimum;
}
