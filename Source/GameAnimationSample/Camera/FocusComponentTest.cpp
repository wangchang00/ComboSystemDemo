#include "FocusComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Components/WidgetComponent.h"
#include "Blueprint/UserWidget.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterFocusTest, "GameAnimationSample.Camera.Focus",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCharacterFocusTest::RunTest(const FString& Parameters)
{
	auto* Instance = NewObject<UGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
	};

	auto Spawn = [World](double X, double Y)
	{
		return World->SpawnActor<AWcCharacter>(FVector(X, Y, 0), FRotator::ZeroRotator);
	};
	auto* Owner = World->SpawnActor<AWcPlayerCharacter>();
	auto* Center = Spawn(600, 0);
	auto* Left = Spawn(500, -400);
	auto* Right = Spawn(500, 400);
	auto* Behind = Spawn(-200, 0);
	if (!TestTrue(TEXT("Characters spawned"), Owner && Center && Left && Right && Behind))
	{
		return false;
	}

	auto* Focus = Owner->FocusComponent.Get();
	if (!TestNotNull(TEXT("Default focus component"), Focus))
	{
		return false;
	}
	TestNull(TEXT("Monsters have no lock component"), Center->FindComponentByClass<UFocusComponent>());
	TestTrue(TEXT("Marker blueprint loaded"), Focus->FocusMarkerClass &&
		Focus->FocusMarkerClass->GetPathName() == TEXT("/Game/Widgets/WBP_FocusMarker.WBP_FocusMarker_C"));
	TestFalse(TEXT("No switch before locking"), Focus->SwitchFocusLeft());
	TestFalse(TEXT("Self excluded"), Focus->SetFocusTarget(Owner));
	TestFalse(TEXT("Free movement before lock"), Owner->GetWantsToStrafe());
	TestTrue(TEXT("Auto search"), Focus->StartFocus());
	TestTrue(TEXT("Lock enables strafe"), Owner->GetWantsToStrafe());
	TestTrue(TEXT("Centered target wins"), Focus->GetFocusTarget() == Center);
	TestTrue(TEXT("Validation timer active"), World->GetTimerManager().IsTimerActive(Focus->CheckTimer));
	TestTrue(TEXT("Switch right"), Focus->SwitchFocusRight());
	TestTrue(TEXT("Right selected"), Focus->GetFocusTarget() == Right);
	TestFalse(TEXT("Cooldown"), Focus->SwitchFocusLeft());
	Focus->StopFocus();
	TestFalse(TEXT("Manual unlock clears strafe"), Owner->GetWantsToStrafe());
	Focus->FocusConfig.SwitchCooldown = 0.f;
	Focus->SetFocusTarget(Center);
	TestFalse(TEXT("Reject zero direction"), Focus->SwitchFocusByDirection(FVector2D::ZeroVector));
	TestFalse(TEXT("No target below"), Focus->SwitchFocusByDirection(FVector2D(0, 1)));
	TestTrue(TEXT("Failed switch keeps target"), Focus->GetFocusTarget() == Center);
	// 右上方向需胜过更近的正右目标，同方向优先相邻点。
	auto* Diagonal = Spawn(600, 240);
	auto* Farther = Spawn(600, 420);
	if (!TestTrue(TEXT("Directional targets spawned"), Diagonal && Farther)) return false;
	Diagonal->SetActorLocation(FVector(600, 240, 240));
	Farther->SetActorLocation(FVector(600, 420, 420));
	Right->SetActorLocation(FVector(600, 120, 0));
	TestTrue(TEXT("Diagonal alignment and screen distance"),
		Focus->SwitchFocusByDirection(FVector2D(8, -8)) && Focus->GetFocusTarget() == Diagonal);
	{
		// 从画面中心看两个目标都在右上方，但从当前锁定点看，下一个目标在正右方。
		TGuardValue<float> NarrowCone(Focus->FocusConfig.SwitchHalfAngle, 15.f);
		Farther->SetActorLocation(FVector(600, 420, 240));
		TestTrue(TEXT("Switch relative to current point, not screen center"),
			Focus->SwitchFocusByDirection(FVector2D(1, 0)) && Focus->GetFocusTarget() == Farther);
	}
	Diagonal->Destroy();
	Farther->Destroy();
	Right->SetActorLocation(FVector(500, 400, 0));
	Focus->SetFocusTarget(Center);
	TestTrue(TEXT("Switch left"), Focus->SwitchFocusLeft());
	TestTrue(TEXT("Left selected"), Focus->GetFocusTarget() == Left);
	Left->AttributeSet->InitHealth(0.f);
	Focus->CheckFocus();
	TestTrue(TEXT("Reacquire after death"), Focus->GetFocusTarget() == Center);
	TestTrue(TEXT("Reacquisition keeps strafe"), Owner->GetWantsToStrafe());
	UDataTable* Table = UDataTableManager::GetConfiguredMonsterTable();
	if (!Table || Table->GetRowNames().IsEmpty())
	{
		AddError(TEXT("Missing monster table fixture"));
		return false;
	}
	Center->MonsterId = Table->GetRowNames()[0];
	auto* Row = Table->FindRow<FMonsterTableRow>(Center->MonsterId, TEXT("FocusTest"));
	if (!TestNotNull(TEXT("Monster settings"), Row)) return false;
	// 临时修改已加载行，作用域退出时恢复，不保存测试数据。
	TGuardValue<FFocusTargetConfig> Restore(Row->FocusTarget, FFocusTargetConfig{});
	Row->FocusTarget.bCanBeFocused = false;
	Focus->CheckFocus();
	TestFalse(TEXT("Target opts out"), Focus->IsFocusing());
	TestFalse(TEXT("Automatic unlock clears strafe"), Owner->GetWantsToStrafe());
	TestFalse(TEXT("Cannot select disabled target"), Focus->SetFocusTarget(Center));
	TestTrue(TEXT("Direct selection ignores cone"), Focus->SetFocusTarget(Behind));
	Behind->SetActorLocation(FVector(-2500, 0, 0));
	Focus->CheckFocus();
	TestFalse(TEXT("Distance break"), Focus->IsFocusing());
	Right->MonsterId = Center->MonsterId;
	Center->MonsterId = TEXT("MissingFocusTestRow");
	Row->FocusTarget.bCanBeFocused = true;
	Row->FocusTarget.FallbackOffset = FVector(0, 0, 30);
	Row->FocusTarget.FocusSocketName = NAME_None;
	Focus->ToggleFocus();
	TestTrue(TEXT("Target owns focus point"), Focus->GetFocusLocation().Equals(FVector(500, 400, 30)));

	auto* Wall = World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(30, 80, 120));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(FVector(250, 200, 0));
	Focus->CheckFocus();
	TestTrue(TEXT("Brief occlusion tolerated"), Focus->IsFocusing());
	Focus->FocusConfig.LostSightDuration = 0.f;
	Focus->CheckFocus();
	TestFalse(TEXT("Occlusion breaks lock"), Focus->IsFocusing());
	TestFalse(TEXT("No visible candidates"), Focus->StartFocus());
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Focus->StartFocus();
	Right->Destroy();
	TestFalse(TEXT("Destroyed target clears strafe before validation timer"), Owner->GetWantsToStrafe());
	Focus->CheckFocus();
	TestFalse(TEXT("Destroyed target clears timer"), World->GetTimerManager().IsTimerActive(Focus->CheckTimer));
	TestTrue(TEXT("No owner rotation"), Owner->GetActorRotation().IsNearlyZero());
	Center->MonsterId = NAME_None;
	TestTrue(TEXT("Select target again"), Focus->SetFocusTarget(Center));
	TestNull(TEXT("No viewport creates no widget"), Focus->FocusMarker.Get());
	TestFalse(TEXT("No manual projection tick"), Focus->IsComponentTickEnabled());
	Center->SetActorLocation(FVector(550, 0, 0));
	TestTrue(TEXT("Moving target"), Focus->GetFocusLocation().Equals(Center->GetActorLocation()));
	Focus->ToggleFocus();
	return true;
}
#endif
