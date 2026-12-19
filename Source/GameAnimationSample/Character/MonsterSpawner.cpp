#include "MonsterSpawner.h"

#include "WcCharacter.h"
#include "Components/ArrowComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "Net/UnrealNetwork.h"

AMonsterSpawner::AMonsterSpawner()
{
	bReplicates = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("SpawnPoint")));
#if WITH_EDITORONLY_DATA
	auto* Arrow = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("SpawnDirection"));
	if (Arrow)
	{
		Arrow->SetupAttachment(RootComponent);
		Arrow->ArrowColor = FColor::Orange;
	}
#endif
}

void AMonsterSpawner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AMonsterSpawner, ManagedMonster);
}

TArray<FString> AMonsterSpawner::GetMonsterIds() const
{
	TArray<FString> Options{FName(NAME_None).ToString()};
	for (FName Id : UDataTableManager::GetMonsterRowNames())
	{
		Options.Add(Id.ToString());
	}
	return Options;
}

#if WITH_EDITOR
void AMonsterSpawner::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshPreview();
}

void AMonsterSpawner::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	RefreshPreview();
}

void AMonsterSpawner::PostUnregisterAllComponents()
{
	if (IsValid(PreviewTable))
	{
		PreviewTable->OnDataTableChanged().RemoveAll(this);
	}
	PreviewTable = nullptr;
	Super::PostUnregisterAllComponents();
}

void AMonsterSpawner::RefreshPreview()
{
	if (IsTemplate() || !GetWorld() || GetWorld()->IsGameWorld() || IsRunningCommandlet())
	{
		return;
	}

	UDataTable* Table = MonsterId.IsNone() ? nullptr : UDataTableManager::GetConfiguredMonsterTable();
	if (Table != PreviewTable)
	{
		if (IsValid(PreviewTable))
		{
			PreviewTable->OnDataTableChanged().RemoveAll(this);
		}
		PreviewTable = Table;
		if (Table)
		{
			Table->OnDataTableChanged().AddUObject(this, &AMonsterSpawner::RefreshPreview);
		}
	}

	const auto* Row = Table ? Table->FindRow<FMonsterTableRow>(MonsterId, TEXT("MonsterPreview"), false) : nullptr;
	UClass* MonsterClass = Row ? Row->MonsterClass.LoadSynchronous() : nullptr;
	const auto* Defaults = MonsterClass ? Cast<AWcCharacter>(MonsterClass->GetDefaultObject()) : nullptr;
	const auto* TemplateMesh = Defaults ? Defaults->GetMesh() : nullptr;
	USkeletalMesh* Mesh = Row ? Row->SkeletalMesh.LoadSynchronous() : nullptr;
	if (!Mesh && TemplateMesh)
	{
		Mesh = TemplateMesh->GetSkeletalMeshAsset();
	}
	if (!Mesh)
	{
		if (IsValid(PreviewMesh))
		{
			PreviewMesh->DestroyComponent();
			PreviewMesh = nullptr;
		}
		return;
	}

	if (!IsValid(PreviewMesh))
	{
		PreviewMesh = NewObject<USkeletalMeshComponent>(this, NAME_None,
			RF_Transient | RF_DuplicateTransient | RF_TextExportTransient);
		PreviewMesh->SetIsVisualizationComponent(true);
		PreviewMesh->SetupAttachment(GetRootComponent());
		PreviewMesh->SetHiddenInGame(true);
		PreviewMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PreviewMesh->SetGenerateOverlapEvents(false);
		PreviewMesh->SetCanEverAffectNavigation(false);
	}
	PreviewMesh->SetRelativeTransform(TemplateMesh ? TemplateMesh->GetRelativeTransform() : FTransform::Identity);
	PreviewMesh->SetSkeletalMesh(Mesh);
	if (!PreviewMesh->IsRegistered())
	{
		PreviewMesh->RegisterComponent();
	}
}
#endif

void AMonsterSpawner::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && bSpawnOnBeginPlay && !MonsterId.IsNone())
	{
		SpawnMonster();
	}
}

AWcCharacter* AMonsterSpawner::SpawnMonster()
{
	if (!HasAuthority() || IsActorBeingDestroyed() || !GetWorld() || !GetWorld()->IsGameWorld())
	{
		return nullptr;
	}
	if (IsValid(ManagedMonster))
	{
		return ManagedMonster;
	}
	if (MonsterId.IsNone() || bSpawning)
	{
		return nullptr;
	}

	TGuardValue<bool> Guard(bSpawning, true);
	UGameInstance* Instance = GetGameInstance();
	auto* Tables = Instance ? Instance->GetSubsystem<UDataTableManager>() : nullptr;
	FMonsterTableRow Row;
	if (!Tables || !Tables->GetMonsterRow(MonsterId, Row))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing monster row '%s'"), *GetName(), *MonsterId.ToString());
		return nullptr;
	}

	UClass* ClassToSpawn = Row.MonsterClass.LoadSynchronous();
	if (!ClassToSpawn || !ClassToSpawn->IsChildOf(AWcCharacter::StaticClass()) ||
		ClassToSpawn->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: invalid class for monster '%s'"), *GetName(), *MonsterId.ToString());
		return nullptr;
	}

	const FTransform SpawnTransform(GetActorRotation(), GetActorLocation());
	AWcCharacter* Monster = GetWorld()->SpawnActorDeferred<AWcCharacter>(
		ClassToSpawn, SpawnTransform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	if (!IsValid(Monster))
	{
		return nullptr;
	}

	// Make the row and initial attributes available to construction scripts and BeginPlay.
	Monster->MonsterId = MonsterId;
	if (Monster->AttributeSet)
	{
		Monster->AttributeSet->InitHealth(FMath::Max(0.f, Row.InitialHealth));
	}
	ManagedMonster = Monster;
	Monster->OnDestroyed.AddDynamic(this, &AMonsterSpawner::HandleMonsterDestroyed);
	Monster->FinishSpawning(SpawnTransform);
	return IsValid(ManagedMonster) ? ManagedMonster.Get() : nullptr;
}

void AMonsterSpawner::HandleMonsterDestroyed(AActor* DestroyedActor)
{
	if (ManagedMonster == DestroyedActor)
	{
		ManagedMonster = nullptr;
	}
}

void AMonsterSpawner::DespawnMonster()
{
	if (HasAuthority() && IsValid(ManagedMonster))
	{
		ManagedMonster->Destroy();
	}
}

AWcCharacter* AMonsterSpawner::RespawnMonster()
{
	if (!HasAuthority() || bSpawning)
	{
		return nullptr;
	}
	DespawnMonster();
	return SpawnMonster();
}

void AMonsterSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DespawnMonster();
	Super::EndPlay(EndPlayReason);
}
