#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "ComboCondition_ElapsedTime.generated.h"

UCLASS(DisplayName="节点停留时间")
class GAMEANIMATIONSAMPLE_API UComboCondition_ElapsedTime : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="最短时间（秒）", meta=(ClampMin="0"))
	float MinSeconds = 0.2f;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
