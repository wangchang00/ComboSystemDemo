#include "ComboCondition_Attribute.h"

#include "../../Character/WcPlayerCharacter.h"

bool UComboCondition_Attribute::CheckCondition_Implementation(AWcPlayerCharacter* Owner)
{
	const auto* ASC = IsValid(Owner) ? Owner->GetASCComponent() : nullptr;
	if (!IsValid(ASC) || !Attribute.IsValid() || !ASC->HasAttributeSetForAttribute(Attribute)) return false;
	const float Value = ASC->GetNumericAttribute(Attribute);
	return bAtLeast ? Value >= Threshold : Value < Threshold;
}
