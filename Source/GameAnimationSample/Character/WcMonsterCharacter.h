// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "WcCharacter.h"
#include "WcMonsterCharacter.generated.h"

UCLASS()
class GAMEANIMATIONSAMPLE_API AWcMonsterCharacter : public AWcCharacter
{
	GENERATED_BODY()

public:
	// Sets default values for this character's properties
	AWcMonsterCharacter();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;
};
