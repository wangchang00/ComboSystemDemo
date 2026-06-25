// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ComboNodeConditionBase.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"
#include "ComboSystemDefinition.generated.h"

/**
 * 
 */
UENUM(BlueprintType)
enum class EComboTransitionType : uint8
{
	InputTrans UMETA(DisplayName = "输入触发"),
	Auto UMETA(DisplayName = "自动触发"),
	Invalid UMETA(Hidden)
};

struct FComboNodeInfoData;

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FComboNodeTransition
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="过渡方式")
	EComboTransitionType Type;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="输入Tag",meta=(Categories = "Input"))
	FGameplayTag InputTag;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="条件",Instanced)
	TArray<UComboNodeConditionBase*> Conditions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="优先级")
	int32 Priority;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName TargetSlotName;
	TSharedPtr<FComboNodeInfoRunTimeData> TargetSlotPtr;

	static FComboNodeTransition InvalidTransition()
	{
		FComboNodeTransition InvalidTransition = FComboNodeTransition();
		InvalidTransition.Type = EComboTransitionType::Invalid;
		return InvalidTransition;
	};
	bool IsValidTransition() const
	{
		return this->Type != EComboTransitionType::Invalid;
	};
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FComboNodeInfoData
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="节点名")
	FName NodeName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite,DisplayName="技能Class")
	TSubclassOf<UGameplayAbility> AbilityClass = nullptr;
	UPROPERTY(EditAnywhere,BlueprintReadWrite,DisplayName="应用打断窗口")
	bool bEnableBlockWindow = true;
	UPROPERTY(EditAnywhere,BlueprintReadWrite,DisplayName="流转情况")
	TArray<FComboNodeTransition> Transitions;
};
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FComboNodeInfoRunTimeData
{
	GENERATED_BODY()
public:
	FComboNodeInfoRunTimeData() = default;
	FComboNodeInfoRunTimeData(const FComboNodeInfoData& InData)
	{
		StaticData = InData;
	}
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite)
	FComboNodeInfoData StaticData;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite)
	bool bActive = false;
	
	FGameplayAbilitySpecHandle CurrentNodeSpec;
};
