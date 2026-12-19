#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameAnimationSample/GAS/WcASCComponent.h"
#include "GameAnimationSample/GAS/WcAttributeSet.h"
#include "GameFramework/Character.h"
#include "WcCharacter.generated.h"

UCLASS()
class GAMEANIMATIONSAMPLE_API AWcCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWcCharacter();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UWcAscComponent* ASCComponent = nullptr;

	UFUNCTION(BlueprintCallable)
	UWcAscComponent* GetASCComponent() { return ASCComponent; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	UWcAttributeSet* AttributeSet = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageShapeComponent> DamageShapeComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageHitProcessComponent> DamageHitProcessComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageCalculateComponent> DamageCaculateComponent;

protected:
	virtual void BeginPlay() override;
};
