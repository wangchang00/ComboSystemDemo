// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerInputManagerComp.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "PlayerInputConfig.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"


// Sets default values for this component's properties
UPlayerInputManagerComp::UPlayerInputManagerComp()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


// Called when the game starts
void UPlayerInputManagerComp::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}

// Called every frame
void UPlayerInputManagerComp::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// ...
}

void UPlayerInputManagerComp::InitPlayerInputSetUp(UEnhancedInputComponent* playerEnhanceInputComp)
{
	ACharacter* player = Cast<ACharacter>(GetOwner());
	if (!player)
		return;
	if (playerEnhanceInputComp && InputSettingsConfig)
	{
		if (InputSettingsConfig->IMC)
		{
			// Add Input Mapping Context
			if (APlayerController* PlayerController = Cast<APlayerController>(player->GetController()))
			{
				if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
				{
					UInputMappingContext* DefaultIMC = InputSettingsConfig->IMC;
					if (DefaultIMC)
						Subsystem->AddMappingContext(DefaultIMC, 0);
				}
			}
		}
		for (auto MapData : InputSettingsConfig->InputDataMappings)
		{
			UInputAction* action  = MapData.InputAction;
			FGameplayTag inputTag = MapData.InputTagData;
			playerEnhanceInputComp->BindAction(action,ETriggerEvent::Triggered,this,&UPlayerInputManagerComp::ProcessAllPlayerInput,inputTag,ETriggerEvent::Triggered);
			playerEnhanceInputComp->BindAction(action,ETriggerEvent::Started,this,&UPlayerInputManagerComp::ProcessAllPlayerInput,inputTag,ETriggerEvent::Started);
			playerEnhanceInputComp->BindAction(action,ETriggerEvent::Ongoing,this,&UPlayerInputManagerComp::ProcessAllPlayerInput,inputTag,ETriggerEvent::Ongoing);
			playerEnhanceInputComp->BindAction(action,ETriggerEvent::Canceled,this,&UPlayerInputManagerComp::ProcessAllPlayerInput,inputTag,ETriggerEvent::Canceled);
			playerEnhanceInputComp->BindAction(action,ETriggerEvent::Completed,this,&UPlayerInputManagerComp::ProcessAllPlayerInput,inputTag,ETriggerEvent::Completed);
		}
	}
}

FDelegateHandle UPlayerInputManagerComp::AddProcessInputDelegate(const FProcessInputDelegate::FDelegate& Delegate)
{
	return ProcessInputDelegate.Add(Delegate);
}

void UPlayerInputManagerComp::AddProcessInputDelegateBP(const FProcessInputDelegateBPEvent& Delegate)
{
	ProcessInputDelegateBP.Add(Delegate);
}

void UPlayerInputManagerComp::ProcessAllPlayerInput(const FInputActionValue& Value, FGameplayTag InputTag,ETriggerEvent Event)
{
	ProcessInputDelegate.Broadcast(Value, InputTag, Event);
	ProcessInputDelegateBP.Broadcast(Value, InputTag, Event);
}

