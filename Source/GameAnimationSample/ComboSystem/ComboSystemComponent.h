// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ComboSystemAsset.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "Components/ActorComponent.h"
#include "ComboSystemComponent.generated.h"

#if WITH_EDITOR
struct FComboDebugInput
{
	FGameplayTag Tag;
	FName From;
	FName Target;
	const TCHAR* Result = nullptr;
};

enum class EComboDebugTrigger : uint8 { Input, Auto, Direct, End };

struct FComboDebugEvent
{
	float Time;
	EComboDebugTrigger Trigger;
	FComboDebugInput Detail;
	bool bSucceeded;
	bool bRootFallback;
};
#endif

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UComboSystemComponent : public UActorComponent
{
	GENERATED_BODY()

#if WITH_DEV_AUTOMATION_TESTS
	friend class FComboRuntimeNodeLifetimeTest;
	friend class FComboAutoTransitionTest;
	friend class FComboConditionsTest;
#endif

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

	/** 成功激活的连续段数，回到根节点后为零。 */
	UFUNCTION(BlueprintPure, Category="ComboSystem")
	int32 GetComboCount() const { return ComboCount; }

	UFUNCTION(BlueprintPure, Category="ComboSystem")
	float GetComboNodeElapsedTime() const { return NodeElapsedTime; }

	/** 目标节点成功切换且技能仍处于激活状态时返回 true。 */
	UFUNCTION(BlueprintCallable)
	bool ActiveComboNode(FComboNodeInfoRunTimeData NodeData);

	UFUNCTION(BlueprintCallable)
	void AddNodeBlockInput(FGameplayTag InputTag);
	UFUNCTION(BlueprintCallable)
	void RemoveNodeBlockInput(FGameplayTag InputTag);
	UFUNCTION(BlueprintCallable)
	bool IsNodeCanBlock(FGameplayTag InputTag);
#if WITH_EDITOR
	const FComboNodeInfoRunTimeData* GetDebugRootNode() const { return RootComboNode.Get(); }
	const TArray<FGameplayTag>& GetDebugBlockInputs() const { return NodeBlockInputTags; }
	const FComboDebugInput& GetDebugLastInput() const { return DebugLastInput; }
	const TArray<FComboDebugEvent>& GetDebugHistory() const { return DebugHistory; }
	FName GetDebugCurrentName() const { return CurrentComboNodeInfoRunTimeData ? CurrentComboNodeInfoRunTimeData->StaticData.NodeName : NAME_None; }
private:
	void TraceTransition(EComboDebugTrigger Trigger, const FComboDebugInput& Detail, bool bSucceeded, bool bRootFallback = false);
	TArray<FComboDebugEvent> DebugHistory;
	TSet<FGameplayTag> DebugComboInputs;
	FComboDebugInput DebugLastInput;
#endif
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

private:
	const FComboNodeTransition* FindTransition(EComboTransitionType Type, FGameplayTag InputTag, bool& bFromRoot) const;
	bool TryActivateNode(const TSharedPtr<FComboNodeInfoRunTimeData>& TargetNode, bool bFromRoot);
	void EnterNode(const TSharedPtr<FComboNodeInfoRunTimeData>& Node, int32 NewCount);

	int64 ActivationId = 0;
	int32 ComboCount = 0;
	float NodeElapsedTime = 0.f;
};






