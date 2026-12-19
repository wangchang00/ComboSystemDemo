#include "ComboCondition_GameplayTag.h"

#include "../../Character/WcPlayerCharacter.h"

bool UComboCondition_GameplayTag::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	const auto* ASC = IsValid(Owner) ? Owner->GetASCComponent() : nullptr;
	return IsValid(ASC) && !Query.IsEmpty() && Query.Matches(ASC->GetOwnedGameplayTags());
}
