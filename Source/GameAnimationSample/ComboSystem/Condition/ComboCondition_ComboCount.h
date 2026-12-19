#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "ComboCondition_ComboCount.generated.h"

UCLASS(DisplayName="连招段数")
class GAMEANIMATIONSAMPLE_API UComboCondition_ComboCount : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="最少段数", meta=(ClampMin="1"))
	int32 Minimum = 1;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
