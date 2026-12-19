#include "ComboCondition_ElapsedTime.h"

#include "../../Character/WcPlayerCharacter.h"

bool UComboCondition_ElapsedTime::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	const auto* Combo = IsValid(Owner) ? Owner->GetComboSystemComponent() : nullptr;
	return IsValid(Combo) && Combo->GetComboNodeElapsedTime() >= MinSeconds;
}
