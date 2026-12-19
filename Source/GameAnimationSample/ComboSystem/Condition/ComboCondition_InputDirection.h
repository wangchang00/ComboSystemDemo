#pragma once

#include "CoreMinimal.h"
#include "../ComboNodeConditionBase.h"
#include "ComboCondition_InputDirection.generated.h"

UENUM()
enum class EComboInputDirection : uint8
{
	Forward UMETA(DisplayName="前"),
	Backward UMETA(DisplayName="后"),
	Left UMETA(DisplayName="左"),
	Right UMETA(DisplayName="右"),
	Neutral UMETA(DisplayName="无方向")
};

/** 使用最近一次移动组件消费的输入，相对于角色朝向判定。 */
UCLASS(DisplayName="移动输入方向")
class GAMEANIMATIONSAMPLE_API UComboCondition_InputDirection : public UComboNodeConditionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="方向")
	EComboInputDirection Direction = EComboInputDirection::Forward;

	UPROPERTY(EditAnywhere, Category="Combo", DisplayName="输入死区", meta=(ClampMin="0", ClampMax="1"))
	float DeadZone = 0.15f;

	virtual bool CheckCondition_Implementation(AWcPlayerCharacter* Owner) override;
};
