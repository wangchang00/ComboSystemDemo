#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "GameplayTagContainer.h"
#include "ComboCondition_GameplayTag.generated.h"

UCLASS(DisplayName="角色标签查询")
class GAMEANIMATIONSAMPLE_API UComboCondition_GameplayTag : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="标签查询")
	FGameplayTagQuery Query;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
