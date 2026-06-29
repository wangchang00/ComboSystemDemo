// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"
#include "GameAnimationSample/GAS/WcASCComponent.h"
#include "GameAnimationSample/GAS/WcAttributeSet.h"
#include "GameAnimationSample/PlayerInput/PlayerInputManagerComp.h"
#include "GameFramework/Character.h"
#include "WcPlayerCharacter.generated.h"

UCLASS()
class GAMEANIMATIONSAMPLE_API AWcPlayerCharacter : public ACharacter,public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AWcPlayerCharacter();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// Called to bind functionality to input
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// ASC
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	UWcAscComponent* ASCComponent = nullptr;
	UFUNCTION(BlueprintCallable)
	UWcAscComponent* GetASCComponent(){ return  ASCComponent;}
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	UWcAttributeSet* AttributeSet = nullptr;
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	UComboSystemComponent* ComboSystemComponent = nullptr;
	UFUNCTION(BlueprintCallable)
	UComboSystemComponent* GetComboSystemComponent(){ return ComboSystemComponent;}
	// Input
	UPROPERTY(EditAnywhere,BlueprintReadWrite)
	UPlayerInputManagerComp* InputManagerComp = nullptr;
	UFUNCTION(BlueprintCallable)
	UPlayerInputManagerComp* GetInputManagerComp(){ return InputManagerComp;}
};
