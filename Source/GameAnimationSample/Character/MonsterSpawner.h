#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MonsterSpawner.generated.h"

class AWcCharacter;

// One level-placed spawn point owns one monster at a time.
UCLASS(Blueprintable)
class GAMEANIMATIONSAMPLE_API AMonsterSpawner : public AActor
{
	GENERATED_BODY()

public:
	AMonsterSpawner();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster", meta=(GetOptions="GetMonsterIds"))
	FName MonsterId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster")
	bool bSpawnOnBeginPlay = true;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Replicated, Category="Monster")
	TObjectPtr<AWcCharacter> ManagedMonster;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Monster")
	AWcCharacter* SpawnMonster();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Monster")
	void DespawnMonster();

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Monster")
	AWcCharacter* RespawnMonster();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
#if WITH_EDITOR
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;
#endif
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
#if WITH_EDITORONLY_DATA
	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<class USkeletalMeshComponent> PreviewMesh;

	UPROPERTY(Transient, DuplicateTransient)
	TObjectPtr<class UDataTable> PreviewTable;
#endif

#if WITH_EDITOR
	void RefreshPreview();
#endif

	UFUNCTION()
	TArray<FString> GetMonsterIds() const;

	UFUNCTION()
	void HandleMonsterDestroyed(AActor* DestroyedActor);

	bool bSpawning = false;
};
