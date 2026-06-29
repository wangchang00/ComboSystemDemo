// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EnhancedInputComponent.h"
#include "GameplayTagContainer.h"
#include "Components/ActorComponent.h"
#include "PlayerInputManagerComp.generated.h"

class UPlayerInputConfig;
// C++ delegate
DECLARE_MULTICAST_DELEGATE_ThreeParams(FProcessInputDelegate,const FInputActionValue&,FGameplayTag,ETriggerEvent);
// BP delegate
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FProcessInputDelegateBP,const FInputActionValue&, Value,FGameplayTag ,InputTag,ETriggerEvent ,Event);
DECLARE_DYNAMIC_DELEGATE_ThreeParams(FProcessInputDelegateBPEvent,const FInputActionValue&, Value,FGameplayTag ,InputTag,ETriggerEvent ,Event);
UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UPlayerInputManagerComp : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UPlayerInputManagerComp();

public:
	// Called every frame
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
	                           FActorComponentTickFunction* ThisTickFunction) override;
	// Init Function Must Be Called
	void InitPlayerInputSetUp(UEnhancedInputComponent* playerEnhanceInputComp);

	/*InputManagerComp->AddProcessInputDelegate(FProcessInputDelegate::FDelegate::CreateUObject(this, &ThisClass::OnProcessInput));*/
	FDelegateHandle AddProcessInputDelegate(const FProcessInputDelegate::FDelegate& Delegate);

	UFUNCTION(BlueprintCallable, Category = "Input")
	void AddProcessInputDelegateBP(const FProcessInputDelegateBPEvent& Delegate);
	
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UPlayerInputConfig* InputSettingsConfig;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	// Input Process
	void ProcessAllPlayerInput(const FInputActionValue& Value,FGameplayTag InputTag,ETriggerEvent Event);

private:
	FProcessInputDelegate ProcessInputDelegate;
	FProcessInputDelegateBP ProcessInputDelegateBP;
};
