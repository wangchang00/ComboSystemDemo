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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Animation")
	TObjectPtr<UCharacterAnimationConfig> AnimationConfig;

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
};
