// Fill out your copyright notice in the Description page of Project Settings.


#include "WcMonsterCharacter.h"


// Sets default values
AWcMonsterCharacter::AWcMonsterCharacter()
{
	// Set this character to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;
}

// Called when the game starts or when spawned
void AWcMonsterCharacter::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void AWcMonsterCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
}
