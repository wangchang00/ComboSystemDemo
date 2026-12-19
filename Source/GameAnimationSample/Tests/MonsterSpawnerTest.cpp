#include "GameAnimationSample/Character/MonsterSpawner.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimInstance.h"
#include "UObject/UnrealType.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterSpawnerTest, "GameAnimationSample.Monster.Spawner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterSpawnerTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		World->EndPlay(EEndPlayReason::Quit);
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	const auto Ids = UDataTableManager::GetMonsterRowNames();
	if (!TestFalse(TEXT("Monster dropdown is populated"), Ids.IsEmpty())) return false;
	const FName Id = Ids[0];
	FMonsterTableRow Row;
	auto* Tables = Instance->GetSubsystem<UDataTableManager>();
	if (!Tables || !TestTrue(TEXT("Monster row"), Tables->GetMonsterRow(Id, Row))) return false;

	const FVector Location(300.f, 100.f, 200.f);
	auto* Spawner = World->SpawnActor<AMonsterSpawner>(Location, FRotator(0.f, 90.f, 0.f));
	if (!TestNotNull(TEXT("Spawner"), Spawner)) return false;
	Spawner->MonsterId = Id;
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	AWcCharacter* First = Spawner->ManagedMonster;
	if (!TestNotNull(TEXT("Auto spawn"), First)) return false;
	TestTrue(TEXT("Class from row"), First->GetClass() == Row.MonsterClass.Get());
	TestNull(TEXT("No preview in game"), Spawner->FindComponentByClass<USkeletalMeshComponent>());
	auto* Defaults = First->GetClass()->GetDefaultObject<AWcCharacter>()->GetMesh();
	auto* Driver = First->GetMesh();
	TestTrue(TEXT("Driver mesh preserved"), Driver->GetSkeletalMeshAsset() == Defaults->GetSkeletalMeshAsset());
	TestTrue(TEXT("Driver AnimBP preserved"), Driver->GetAnimClass() == Defaults->GetAnimClass());
	USkeletalMesh* ExpectedMesh = Row.SkeletalMesh.LoadSynchronous();
	if (ExpectedMesh && ExpectedMesh->GetSkeleton() != Driver->GetSkeletalMeshAsset()->GetSkeleton()
		&& Row.RetargetTag.IsNone())
	{
		TestNull(TEXT("No retargeting without a tag"), First->DisplayMesh.Get());
		TestTrue(TEXT("Original mesh remains visible"), Driver->IsVisible());
	}
	else if (ExpectedMesh && ExpectedMesh != Driver->GetSkeletalMeshAsset())
	{
		auto* Display = First->DisplayMesh.Get();
		if (!TestNotNull(TEXT("Display component"), Display)) return false;
		TestTrue(TEXT("Table appearance"), Display->GetSkeletalMeshAsset() == ExpectedMesh);
		TestTrue(TEXT("Attached to driver"), Display->GetAttachParent() == Driver);
		TestTrue(TEXT("Only appearance visible"), Display->IsVisible() && !Driver->IsVisible());
		TestTrue(TEXT("No duplicate collision"), Display->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		TestTrue(TEXT("Hidden driver updates bones"), Driver->VisibilityBasedAnimTickOption ==
			EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones);
		if (ExpectedMesh->GetSkeleton() != Driver->GetSkeletalMeshAsset()->GetSkeleton())
		{
			UAnimInstance* Anim = Display->GetAnimInstance();
			if (!TestNotNull(TEXT("Retarget instance"), Anim)) return false;
			Driver->TickAnimation(1.f / 30.f, false);
			Driver->RefreshBoneTransforms();
			Display->TickAnimation(1.f / 30.f, false);
			Display->RefreshBoneTransforms();
			const auto* Property = FindFProperty<FObjectPropertyBase>(Anim->GetClass(), TEXT("IKRetargeter"));
			UObject* Selected = Property ? Property->GetObjectPropertyValue_InContainer(Anim) : nullptr;
			if (!TestNotNull(TEXT("Generic AnimBP selected an IK Retargeter"), Selected)) return false;
			TestTrue(TEXT("Display uses configured tag"), Display->ComponentHasTag(Row.RetargetTag));
		}
	}
	else
	{
		TestNull(TEXT("No duplicate mesh for original appearance"), First->DisplayMesh.Get());
	}
	// Possession transfers pawn ownership to its controller.
	TestTrue(TEXT("Spawn owner or controller"), First->GetOwner() == Spawner ||
		(First->GetController() && First->GetOwner() == First->GetController()));
	TestTrue(TEXT("Location"), First->GetActorLocation().Equals(Location, 0.1f));
	TestTrue(TEXT("Facing"), First->GetActorForwardVector().Equals(FVector::RightVector, 0.01f));
	TestEqual(TEXT("Monster ID"), First->MonsterId, Id);
	TestEqual(TEXT("Health"), First->AttributeSet->GetHealth(), Row.InitialHealth);
	TestTrue(TEXT("No duplicate"), Spawner->SpawnMonster() == First);
	First->Destroy();
	TestNull(TEXT("External destruction"), Spawner->ManagedMonster.Get());
	auto* Second = Spawner->SpawnMonster();
	if (!TestNotNull(TEXT("Manual spawn"), Second)) return false;
	auto* Third = Spawner->RespawnMonster();
	if (!TestNotNull(TEXT("Respawn"), Third)) return false;
	TestTrue(TEXT("Replaced previous monster"), !IsValid(Second) && Third != Second);
	Spawner->Destroy();
	TestFalse(TEXT("Spawner destruction cleans up monster"), IsValid(Third));
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterPreviewTest, "GameAnimationSample.Monster.Preview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterPreviewTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Spawner = World->SpawnActor<AMonsterSpawner>();
	if (!TestNotNull(TEXT("Preview spawner"), Spawner)) return false;
	const auto Ids = UDataTableManager::GetMonsterRowNames();
	if (!TestFalse(TEXT("Monster dropdown is populated"), Ids.IsEmpty())) return false;
	Spawner->MonsterId = Ids[0];
	Spawner->RerunConstructionScripts();
	auto* Preview = Spawner->FindComponentByClass<USkeletalMeshComponent>();
	if (!TestNotNull(TEXT("Preview component"), Preview)) return false;
	TestNull(TEXT("No gameplay pawn"), Spawner->ManagedMonster.Get());
	TestTrue(TEXT("Transient editor component"), Preview->IsEditorOnly() && Preview->HasAnyFlags(RF_Transient));
	TestTrue(TEXT("No collision"), Preview->GetCollisionEnabled() == ECollisionEnabled::NoCollision);

	auto* Table = UDataTableManager::GetConfiguredMonsterTable();
	auto* Row = Table->FindRow<FMonsterTableRow>(Spawner->MonsterId, TEXT("PreviewTest"));
	if (!TestNotNull(TEXT("Preview row"), Row)) return false;
	auto* MonsterClass = Row->MonsterClass.LoadSynchronous();
	if (!TestNotNull(TEXT("Monster blueprint"), MonsterClass)) return false;
	auto* TemplateMesh = MonsterClass->GetDefaultObject<AWcCharacter>()->GetMesh();
	TestTrue(TEXT("Blueprint offset"), Preview->GetRelativeTransform().Equals(TemplateMesh->GetRelativeTransform()));
	// Exercise the change notification without saving or dirtying the source table.
	const auto SavedMesh = Row->SkeletalMesh;
	ON_SCOPE_EXIT { Row->SkeletalMesh = SavedMesh; Table->OnDataTableChanged().Broadcast(); };
	Row->SkeletalMesh.Reset();
	Table->OnDataTableChanged().Broadcast();
	TestTrue(TEXT("Blueprint fallback"), Preview->GetSkeletalMeshAsset() == TemplateMesh->GetSkeletalMeshAsset());
	Row->SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/UE5_Mannequins/Meshes/SKM_Manny.SKM_Manny")));
	Table->OnDataTableChanged().Broadcast();
	TestTrue(TEXT("Live table override"), Row->SkeletalMesh.IsValid() && Preview->GetSkeletalMeshAsset() == Row->SkeletalMesh.Get());
	Spawner->MonsterId = NAME_None;
	Spawner->RerunConstructionScripts();
	TestNull(TEXT("Clear preview"), Spawner->FindComponentByClass<USkeletalMeshComponent>());
	return true;
}
#endif
#endif
