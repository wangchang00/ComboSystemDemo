#include "FocusCameraModify.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "FocusComponent.h"
#include "WcCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/Character/WcPlayerController.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFocusCameraModifyTest, "GameAnimationSample.Camera.Modify",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FFocusCameraModifyTest::RunTest(const FString& Parameters)
{
	auto* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	// 使用项目实际配置的控制器，不重新接管当前玩家，避免重复执行主角蓝图的输入绑定。
	auto* Mode = LoadClass<AGameModeBase>(nullptr, TEXT("/Game/Blueprints/GM_Sandbox.GM_Sandbox_C"));
	if (!World || !TestNotNull(TEXT("Sandbox game mode"), Mode)) return false;
	const auto ControllerClass = Mode->GetDefaultObject<AGameModeBase>()->PlayerControllerClass;
	if (!TestTrue(TEXT("Sandbox uses native player controller"), ControllerClass == AWcPlayerController::StaticClass())) return false;
	auto* PC = World->SpawnActor<APlayerController>(ControllerClass);
	if (!TestNotNull(TEXT("Sandbox controller"), PC)) return false;
	auto* Manager = Cast<AWcCameraManager>(PC->PlayerCameraManager);
	const FVector Start(0, 0, 10000);
	auto* Hero = World->SpawnActor<AWcPlayerCharacter>(Start, FRotator::ZeroRotator);
	auto* Left = World->SpawnActor<AWcCharacter>(Start + FVector(500,-500,0), FRotator::ZeroRotator);
	auto* Right = World->SpawnActor<AWcCharacter>(Start + FVector(500,500,0), FRotator::ZeroRotator);
	ON_SCOPE_EXIT
	{
		if (Hero) Hero->FocusComponent->StopFocus();
		PC->Destroy();
		if (Hero) Hero->Destroy();
		if (Left) Left->Destroy();
		if (Right) Right->Destroy();
	};
	if (!TestTrue(TEXT("Spawn actors"), Hero && Left && Right)) return false;
	PC->Possess(Hero);
	PC->SetViewTarget(Hero);
	if (!TestTrue(TEXT("Sandbox uses project camera manager"), IsValid(Manager))) return false;

	auto Rotate = [Manager](FRotator View, FRotator Input)
	{
		Manager->ProcessViewRotation(1.f / 60.f, View, Input);
		return View.GetNormalized();
	};
	const FRotator Input(5, 12, 0);
	TestTrue(TEXT("Free input"), Rotate(FRotator::ZeroRotator, Input).Equals(Input));
	auto* Focus = Hero->FocusComponent.Get();
	TestTrue(TEXT("Lock right"), Focus->SetFocusTarget(Right));
	const auto Smoothed = Rotate(FRotator::ZeroRotator, FRotator(5,-12,0));
	TestTrue(TEXT("Smooth yaw and pitch"), Smoothed.Yaw > 0 && Smoothed.Yaw < 45 && Smoothed.Pitch < 0 && Smoothed.Pitch > -10);
	Focus->FocusCameraConfig.bEnabled = false;
	TestTrue(TEXT("Component disables camera without unlocking"), Focus->IsFocusing() && Rotate(FRotator::ZeroRotator, Input).Equals(Input));
	Focus->FocusCameraConfig.bEnabled = true;
	Focus->FocusCameraConfig.YawSpeed = Focus->FocusCameraConfig.PitchSpeed = 0.f;
	TestTrue(TEXT("Locked input suppressed"), Rotate(FRotator::ZeroRotator, Input).Equals(FRotator(-10,45,0), 0.01));
	TestTrue(TEXT("Switch left"), Focus->SetFocusTarget(Left));
	TestTrue(TEXT("Uses new target"), Rotate(Smoothed, Input).Equals(FRotator(-10,-45,0), 0.01));
	Left->SetActorLocation(Start + FVector(200,0,800));
	TestTrue(TEXT("Pitch limit"), Rotate(Smoothed, Input).Equals(FRotator(30,0,0), 0.01));
	Left->SetActorLocation(Start + FVector(10,0,400));
	TestTrue(TEXT("Hold at close range"), Rotate(Smoothed, Input).Equals(Smoothed, 0.01));
	PC->SetViewTarget(Right);
	TestTrue(TEXT("External view ignores lock"), Rotate(FRotator::ZeroRotator, Input).Equals(Input));
	PC->SetViewTarget(Hero);
	Focus->StopFocus();
	TestTrue(TEXT("Unlock restores look"), Rotate(FRotator::ZeroRotator, Input).Equals(Input));
	return true;
}
#endif
