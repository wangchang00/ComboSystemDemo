// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ComboSystemAsset.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "Components/ActorComponent.h"
#include "ComboSystemComponent.generated.h"


UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UComboSystemComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UComboSystemComponent();
	
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;

	UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="ComboSystem")
	UComboSystemAsset* ComboAsset = nullptr;

	UFUNCTION(BlueprintCallable)
	FComboNodeInfoRunTimeData GetCurrentActiveComboNode();
	TSharedPtr<FComboNodeInfoRunTimeData> GetCurrentActiveComboNodePtr();
	
	UFUNCTION(BlueprintCallable)
	FComboNodeTransition  GetCurrentNextTransitionFromInput(FGameplayTag InputTag);

	TArray<FComboNodeTransition> CheckNodeTransitionsFromInput(TSharedPtr<FComboNodeInfoRunTimeData> Node,FGameplayTag inputTag);
	FComboNodeTransition 	GetMaxPriorityTransition(TArray<FComboNodeTransition> Transitions);

	UFUNCTION(BlueprintCallable)
	void ActiveComboNode(FComboNodeInfoRunTimeData NodeData);

	UFUNCTION(BlueprintCallable)
	void AddNodeBlockInput(FGameplayTag InputTag);
	UFUNCTION(BlueprintCallable)
	void RemoveNodeBlockInput(FGameplayTag InputTag);
	UFUNCTION(BlueprintCallable)
	bool IsNodeCanBlock(FGameplayTag InputTag);
protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	void InitRunTimeDataFromAsset(UComboSystemAsset* Asset);
	void ProcessComboSwitchFromInput(const FInputActionValue& Value, FGameplayTag InputTag,ETriggerEvent Event);
	void ProcessOnNodeAbilityEnded(const FAbilityEndedData& EndedData);
	
	UPROPERTY(VisibleAnywhere,BlueprintReadWrite,Category="ComboSystem")
	TArray<FComboNodeInfoRunTimeData> AllRunTimeComboData;
	
	TMap<FName, TSharedPtr<FComboNodeInfoRunTimeData>> RuntimeNodeByName;
	TSharedPtr<FComboNodeInfoRunTimeData> CurrentComboNodeInfoRunTimeData; 
	TSharedPtr<FComboNodeInfoRunTimeData> RootComboNode;

	TArray<FGameplayTag>				  NodeBlockInputTags;
};






