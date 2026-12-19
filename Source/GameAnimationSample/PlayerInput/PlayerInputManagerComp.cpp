// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerInputManagerComp.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "PlayerInputConfig.h"
#include "PlayerInputDisablePreset.h"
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

	RemoveExpiredPreInputs();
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

void UPlayerInputManagerComp::DisableInput(FGameplayTag InputTag, ETriggerEvent Event, UObject* DisableSource)
{
	if (!IsValid(DisableSource) || !InputTag.IsValid()) return;
	++DisabledInputs.FindOrAdd(DisableSource).FindOrAdd(InputTag).FindOrAdd(Event);
}

void UPlayerInputManagerComp::ClearInputDisable(FGameplayTag InputTag, ETriggerEvent Event, UObject* DisableSource)
{
	if (TMap<FGameplayTag, TMap<ETriggerEvent, int32>>* Tags = DisabledInputs.Find(DisableSource))
	{
		if (TMap<ETriggerEvent, int32>* Events = Tags->Find(InputTag))
		{
			Events->Remove(Event);
			if (Events->IsEmpty()) Tags->Remove(InputTag);
		}
		if (Tags->IsEmpty()) DisabledInputs.Remove(DisableSource);
	}
}

void UPlayerInputManagerComp::DisableInputsByPreset(UPlayerInputDisablePreset* Preset, UObject* DisableSource)
{
	if (!IsValid(Preset) || !IsValid(DisableSource)) return;
	for (const FInputDisableEntry& Entry : Preset->InputDisables) DisableInput(Entry.InputTag, Entry.InputEvent, DisableSource);
}

void UPlayerInputManagerComp::ClearInputDisablesBySource(UObject* DisableSource)
{
	if (DisableSource) DisabledInputs.Remove(DisableSource);
}

void UPlayerInputManagerComp::ClearAllInputDisables()
{
	DisabledInputs.Empty();
}

int32 UPlayerInputManagerComp::GetInputDisableCount(FGameplayTag InputTag, ETriggerEvent Event) const
{
	int32 TotalCount = 0;
	for (const auto& SourceEntry : DisabledInputs)
	{
		if (const TMap<FGameplayTag, TMap<ETriggerEvent, int32>>* Tags = &SourceEntry.Value)
		{
			if (const TMap<ETriggerEvent, int32>* Events = Tags->Find(InputTag)) TotalCount += Events->FindRef(Event);
		}
	}
	return TotalCount;
}

void UPlayerInputManagerComp::ProcessAllPlayerInput(const FInputActionValue& Value, FGameplayTag InputTag, ETriggerEvent Event)
{
	InjectInput(InputTag, Event, Value);
}

bool UPlayerInputManagerComp::InjectInput(FGameplayTag InputTag, ETriggerEvent Event, const FInputActionValue& Value,bool NeedStorePreInput)
{
	if (!InputTag.IsValid() || Event == ETriggerEvent::None)
	{
		return false;
	}

	DebugLastInputTag = InputTag;
	DebugLastInputEvent = Event;
	DebugLastInputValue = Value;
	bHasDebugLastInput = true;
	bDebugLastInputBlocked = GetInputDisableCount(InputTag, Event) > 0;
	if (bDebugLastInputBlocked)
	{
		return false;
	}
	if (NeedStorePreInput)
	{
		StorePreInput(InputTag, Event, Value);
	}
	
	ProcessInputDelegate.Broadcast(Value, InputTag, Event);
	ProcessInputDelegateBP.Broadcast(Value, InputTag, Event);
	return true;
}


void UPlayerInputManagerComp::StorePreInput(FGameplayTag InputTag, ETriggerEvent Event, const FInputActionValue& Value)
{
	if (!InputSettingsConfig) return;
	const float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	for (const FPreInputConfig& Config : InputSettingsConfig->PreInputConfigs)
	{
		if (Config.InputTag == InputTag && Config.AcceptedEvents.Contains(Event))
		{
			FStoredPreInput& Stored = StoredPreInputs.AddDefaulted_GetRef();
			Stored.InputTag = InputTag;
			Stored.InputEvent = Event;
			Stored.InputValue = Value;
			Stored.Priority = Config.Priority;
			Stored.CacheTime = CurrentTime;
			Stored.ExpireTime = CurrentTime + FMath::Max(Config.StorageTime, 0.0f);
		}
	}
}

void UPlayerInputManagerComp::RemoveExpiredPreInputs()
{
	const float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	StoredPreInputs.RemoveAll([CurrentTime](const FStoredPreInput& Input)
	{
		return Input.ExpireTime <= CurrentTime;
	});
}

TArray<FStoredPreInput> UPlayerInputManagerComp::GetStoredPreInputs()
{
	RemoveExpiredPreInputs();
	TArray<FStoredPreInput> SortedInputs = StoredPreInputs;
	SortedInputs.Sort([](const FStoredPreInput& A, const FStoredPreInput& B)
	{
		if (A.Priority != B.Priority) return A.Priority > B.Priority;
		return A.CacheTime > B.CacheTime;
	});
	return SortedInputs;
}

bool UPlayerInputManagerComp::GetBestPreInput(FStoredPreInput& OutPreInput)
{
	const TArray<FStoredPreInput> SortedInputs = GetStoredPreInputs();
	if (SortedInputs.IsEmpty()) return false;
	OutPreInput = SortedInputs[0];
	return true;
}

void UPlayerInputManagerComp::ClearPreInputCache()
{
	StoredPreInputs.Empty();
}

void UPlayerInputManagerComp::ClearPreInputCacheByTag(FGameplayTag InputTag)
{
	StoredPreInputs.RemoveAll([InputTag](const FStoredPreInput& Input)
	{
		return Input.InputTag == InputTag;
	});
}
