#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "AttributeSet.h"
#include "ComboCondition_Attribute.generated.h"

UCLASS(DisplayName="GAS 属性阈值")
class GAMEANIMATIONSAMPLE_API UComboCondition_Attribute : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="属性")
	FGameplayAttribute Attribute;

	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="阈值")
	float Threshold = 0.f;

	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="大于等于（取消勾选为小于）")
	bool bAtLeast = true;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
