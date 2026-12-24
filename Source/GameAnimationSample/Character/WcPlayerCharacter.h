#pragma once

#include "CoreMinimal.h"
#include "WcCharacter.h"
#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"
#include "GameAnimationSample/PlayerInput/PlayerInputManagerComp.h"
#include "WcPlayerCharacter.generated.h"

UCLASS(HideCategories=(Monster))
class GAMEANIMATIONSAMPLE_API AWcPlayerCharacter : public AWcCharacter
{
	GENERATED_BODY()

public:
	AWcPlayerCharacter();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UFocusComponent> FocusComponent;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation")
	TObjectPtr<UCharacterAnimationConfig> AnimationConfig;

	/** 直接读取锁定目标，手动解锁、失去目标和自动换目标共用同一判断。 */
	UFUNCTION(BlueprintPure, Category="Animation|Locomotion", meta=(DisplayName="Wants to Strafe"))
	bool GetWantsToStrafe() const;

	/** 步态意图由现有走路、冲刺输入更新，供动作匹配和移动逻辑读取。 */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadWrite, Transient, Category="Animation|Locomotion", meta=(DisplayName="Wants to Walk"))
	bool bWantsToWalk = false;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadWrite, Transient, Category="Animation|Locomotion", meta=(DisplayName="Wants to Sprint"))
	bool bWantsToSprint = false;

	virtual UCharacterAnimationConfig* GetAnimationConfig() const override;

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UComboSystemComponent* ComboSystemComponent = nullptr;

	UFUNCTION(BlueprintCallable)
	UComboSystemComponent* GetComboSystemComponent() { return ComboSystemComponent; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UPlayerInputManagerComp* InputManagerComp = nullptr;

	UFUNCTION(BlueprintCallable)
	UPlayerInputManagerComp* GetInputManagerComp() { return InputManagerComp; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void HandlePlayerInput(const FInputActionValue& Value, FGameplayTag InputTag, ETriggerEvent Event);
	void Move(const FVector2D& Axis);
	void Look(const FVector2D& Axis, bool bGamepad);
	void HandleSwitchInput(const FVector2D& Axis, bool bStick, ETriggerEvent Event);

	UFUNCTION()
	void ResetSwitchInput(AActor* Target);

	FDelegateHandle PlayerInputHandle;
	double MouseGestureStart = 0.;
	FVector2D MouseTravel = FVector2D::ZeroVector;
	bool bMouseSwitched = false;
	bool bStickSwitched = false;
};
