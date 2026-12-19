#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "ComboCondition_IsInAir.generated.h"

UCLASS(DisplayName="空中或地面")
class GAMEANIMATIONSAMPLE_API UComboCondition_IsInAir : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="要求空中（取消勾选要求地面）")
	bool bInAir = true;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
