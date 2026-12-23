// Fill out your copyright notice in the Description page of Project Settings.
#pragma once

#include "CoreMinimal.h"
#include "EnhancedInputComponent.h"
#include "GameplayTagContainer.h"
#include "Components/ActorComponent.h"
#include "PlayerInputManagerComp.generated.h"

class UPlayerInputConfig;
class UPlayerInputDisablePreset;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FProcessInputDelegate, const FInputActionValue&, FGameplayTag, ETriggerEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FProcessInputDelegateBP, const FInputActionValue&, Value, FGameplayTag, InputTag, ETriggerEvent, Event);
DECLARE_DYNAMIC_DELEGATE_ThreeParams(FProcessInputDelegateBPEvent, const FInputActionValue&, Value, FGameplayTag, InputTag, ETriggerEvent, Event);

USTRUCT(BlueprintType)
struct FStoredPreInput
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	FGameplayTag InputTag;
	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	ETriggerEvent InputEvent = ETriggerEvent::Triggered;
	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	FInputActionValue InputValue;
	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	int32 Priority = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	float CacheTime = 0.0f;
	UPROPERTY(BlueprintReadOnly, Category = "Pre Input")
	float ExpireTime = 0.0f;
};

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UPlayerInputManagerComp : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerInputManagerComp();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	void InitPlayerInputSetUp(UEnhancedInputComponent* PlayerEnhanceInputComp);
	FDelegateHandle AddProcessInputDelegate(const FProcessInputDelegate::FDelegate& Delegate);
	void RemoveProcessInputDelegate(FDelegateHandle Handle) { ProcessInputDelegate.Remove(Handle); }
	UFUNCTION(BlueprintCallable, Category = "Input")
	void AddProcessInputDelegateBP(const FProcessInputDelegateBPEvent& Delegate);

	UFUNCTION(BlueprintCallable, Category = "Input")
	void DisableInput(FGameplayTag InputTag, ETriggerEvent Event, UObject* DisableSource);
	UFUNCTION(BlueprintCallable, Category = "Input")
	void ClearInputDisable(FGameplayTag InputTag, ETriggerEvent Event, UObject* DisableSource);
	UFUNCTION(BlueprintCallable, Category = "Input")
	void DisableInputsByPreset(UPlayerInputDisablePreset* Preset, UObject* DisableSource);
	UFUNCTION(BlueprintCallable, Category = "Input")
	void ClearInputDisablesBySource(UObject* DisableSource);
	UFUNCTION(BlueprintCallable, Category = "Input")
	void ClearAllInputDisables();
	UFUNCTION(BlueprintPure, Category = "Input")
	int32 GetInputDisableCount(FGameplayTag InputTag, ETriggerEvent Event) const;

	// 预输入
	UFUNCTION(BlueprintCallable, Category = "Pre Input")
	TArray<FStoredPreInput> GetStoredPreInputs();
	UFUNCTION(BlueprintCallable, Category = "Pre Input")
	bool GetBestPreInput(FStoredPreInput& OutPreInput);
	bool HasDebugLastInput() const { return bHasDebugLastInput; }
	FGameplayTag GetDebugLastInputTag() const { return DebugLastInputTag; }
	ETriggerEvent GetDebugLastInputEvent() const { return DebugLastInputEvent; }
	FInputActionValue GetDebugLastInputValue() const { return DebugLastInputValue; }
	bool WasDebugLastInputBlocked() const { return bDebugLastInputBlocked; }
	UFUNCTION(BlueprintCallable, Category = "Pre Input")
	void ClearPreInputCache();
	UFUNCTION(BlueprintCallable, Category = "Pre Input")
	void ClearPreInputCacheByTag(FGameplayTag InputTag);

	/** 按标签直接分发一次输入事件。标签或事件无效、输入被禁用时返回 false。 */
	UFUNCTION(BlueprintCallable, Category = "Input", meta = (AutoCreateRefTerm = "Value"))
	bool InjectInput(FGameplayTag InputTag, ETriggerEvent Event, const FInputActionValue& Value,bool NeedStorePreInput = true);

	/** 仅在输入回调期间有效，用于区分共用同一标签的鼠标和手柄动作。 */
	bool IsGamepadInput() const { return bDispatchingGamepad; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UPlayerInputConfig* InputSettingsConfig;
protected:
	virtual void BeginPlay() override;
	void ProcessAllPlayerInput(const FInputActionValue& Value, FGameplayTag InputTag, ETriggerEvent Event, bool bFromGamepad);
private:
	bool bDispatchingGamepad = false;
	FProcessInputDelegate ProcessInputDelegate;
	FProcessInputDelegateBP ProcessInputDelegateBP;
	TMap<TWeakObjectPtr<UObject>, TMap<FGameplayTag, TMap<ETriggerEvent, int32>>> DisabledInputs;
	TArray<FStoredPreInput> StoredPreInputs;
	FGameplayTag DebugLastInputTag;
	ETriggerEvent DebugLastInputEvent = ETriggerEvent::None;
	FInputActionValue DebugLastInputValue;
	bool bHasDebugLastInput = false;
	bool bDebugLastInputBlocked = false;
	void RemoveExpiredPreInputs();
	void StorePreInput(FGameplayTag InputTag, ETriggerEvent Event, const FInputActionValue& Value);
};
