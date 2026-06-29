// Fill out your copyright notice in the Description page of Project Settings.


#include "WcPlayerCharacter.h"

#include "EnhancedInputComponent.h"

// Sets default values
AWcPlayerCharacter::AWcPlayerCharacter()
{
	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
	ASCComponent = CreateDefaultSubobject<UWcAscComponent>("ASCComponent");
	AttributeSet = CreateDefaultSubobject<UWcAttributeSet>("AttributeSet");
	InputManagerComp = CreateDefaultSubobject<UPlayerInputManagerComp>("InputComponent");
	ComboSystemComponent = CreateDefaultSubobject<UComboSystemComponent>("ComboSystemComponent");
}

// Called when the game starts or when spawned
void AWcPlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	
	if (ASCComponent)
	{
		ASCComponent->InitAbilityActorInfo(this, this);
		ASCComponent->AddAttributeSetSubobject(AttributeSet);
	}
}

// Called every frame
void AWcPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AWcPlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// Setup some bindings - we are currently using Enhanced Input and just using some input actions assigned in editor for simplicity
	if (UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		InputManagerComp->InitPlayerInputSetUp(Input);
	}
}

UAbilitySystemComponent* AWcPlayerCharacter::GetAbilitySystemComponent() const
{
	return ASCComponent;
}

