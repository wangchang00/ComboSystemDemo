#include "FocusComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Components/WidgetComponent.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/PlayerInput/PlayerInputConfig.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

// 在独立游戏视口验证 UMG 生命周期，编辑器无视口的目标管理测试单独运行。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFocusMarkerTest, "GameAnimationSample.Camera.Marker",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::EngineFilter)

bool FFocusMarkerTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (!TestNotNull(TEXT("Local player"), Player)) return false;
	APawn* Previous = Player->GetPawn();
	const FRotator Rotation = Player->GetControlRotation();
	const FVector Start(0, 0, 10000);
	auto* Owner = World->SpawnActor<AWcPlayerCharacter>(Start, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player character"), Owner)) return false;
	Player->Possess(Owner);
	Player->SetControlRotation(FRotator::ZeroRotator);
	Player->SetViewTarget(Owner);
	Player->PlayerCameraManager->UpdateCamera(0.f);
	FVector Eye;
	FRotator View;
	Player->GetPlayerViewPoint(Eye, View);
	auto* First = World->SpawnActor<AWcCharacter>(Eye + View.RotateVector(FVector(600, 0, 0)), FRotator::ZeroRotator);
	auto* Second = World->SpawnActor<AWcCharacter>(Eye + View.RotateVector(FVector(600, 200, 0)), FRotator::ZeroRotator);
	UFocusComponent* Focus = Owner->FocusComponent.Get();
	ON_SCOPE_EXIT
	{
		Focus->StopFocus();
		if (Previous) Player->Possess(Previous);
		Player->SetControlRotation(Rotation);
		Owner->Destroy();
		if (First) First->Destroy();
		if (Second) Second->Destroy();
	};
	if (!TestTrue(TEXT("Two target actors"), First && Second)) return false;
	auto& Config = Focus->MarkerScaleConfig;
	Config.ReferenceHeight = 1.f;
	TestTrue(TEXT("Initial lock"), Focus->SetFocusTarget(First));
	auto* Marker = Owner->FindComponentByClass<UWidgetComponent>();
	if (!TestNotNull(TEXT("Player owns marker"), Marker)) return false;
	TestTrue(TEXT("Screen space"), Marker->GetWidgetSpace() == EWidgetSpace::Screen);
	TestTrue(TEXT("Marker visible"), Marker->IsVisible() && Marker->GetUserWidgetObject()
		&& Marker->GetUserWidgetObject()->IsA(Focus->FocusMarkerClass));
	TestTrue(TEXT("Centered pivot"), Marker->GetPivot().Equals(FVector2D(0.5, 0.5)));
	TestTrue(TEXT("Scale tick active"), Focus->IsComponentTickEnabled());
	auto Scale = [Marker]() { return float(Marker->GetUserWidgetObject()->GetRenderTransform().Scale.X); };
	auto TickScale = [Focus](float DeltaTime)
	{
		static_cast<UActorComponent*>(Focus)->TickComponent(DeltaTime, LEVELTICK_All, &Focus->PrimaryComponentTick);
	};
	TestTrue(TEXT("Initial scale capped immediately"), FMath::IsNearlyEqual(Scale(), Config.MaxScale));
	Config.ReferenceHeight = 100000.f;
	TickScale(1.f / 60.f);
	TestTrue(TEXT("Smooth shrink"), Scale() > Config.MinScale && Scale() < Config.MaxScale);
	TickScale(1.f);
	TestTrue(TEXT("Minimum scale"), FMath::IsNearlyEqual(Scale(), Config.MinScale));

	// 在当前视口校准参考高度，距离加倍后投影高度应减半。
	const FVector Half(0, 0, First->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FVector2D Top, Bottom;
	if (!Player->ProjectWorldLocationToScreen(First->GetActorLocation() + Half, Top, true)
		|| !Player->ProjectWorldLocationToScreen(First->GetActorLocation() - Half, Bottom, true)) return false;
	Config.ReferenceHeight = FMath::Abs(Top.Y - Bottom.Y) / UWidgetLayoutLibrary::GetViewportScale(World);
	TickScale(1.f);
	TestTrue(TEXT("DPI adjusted reference scale"), FMath::IsNearlyEqual(Scale(), 1.f, 0.001f));
	First->AddActorWorldOffset(View.Vector() * 600);
	TickScale(1.f);
	TestTrue(TEXT("Twice the distance halves size"), FMath::IsNearlyEqual(Scale(), 0.5f, 0.01f));
	First->AddActorWorldOffset(View.RotateVector(FVector(0, -150, 0)));
	TestTrue(TEXT("Follows moving target"), Marker->GetComponentLocation().Equals(Focus->GetFocusLocation()));
	TestTrue(TEXT("Switch lock"), Focus->SetFocusTarget(Second));
	TestTrue(TEXT("Switch keeps starting scale"), FMath::IsNearlyEqual(Scale(), 0.5f, 0.01f));
	TickScale(1.f / 60.f);
	TestTrue(TEXT("Smooth growth after switch"), Scale() > 0.5f && Scale() < 1.f);
	TestTrue(TEXT("Same marker follows second target"), Marker->GetAttachParent() == Second->GetRootComponent()
		&& Marker->GetComponentLocation().Equals(Focus->GetFocusLocation()));
	Focus->StopFocus();
	TestFalse(TEXT("Unlock stops scale tick"), Focus->IsComponentTickEnabled());
	Config.bEnabled = false;
	TestFalse(TEXT("Hidden on unlock"), Marker->IsVisible());
	TestNull(TEXT("Detached on unlock"), Marker->GetAttachParent());
	TestTrue(TEXT("Reuses marker on relock"), Focus->SetFocusTarget(First) && Marker->IsVisible()
		&& Marker->GetAttachParent() == First->GetRootComponent());
	TestTrue(TEXT("Fixed size when disabled"), FMath::IsNearlyEqual(Scale(), 1.f) && !Focus->IsComponentTickEnabled());

	// 验证项目输入配置，并走正式输入分发路径，覆盖标记缩放 Tick 关闭的情况。
	auto* Settings = LoadObject<UPlayerInputConfig>(nullptr, TEXT("/Game/Input/InputConfig.InputConfig"));
	if (!TestNotNull(TEXT("Player input config"), Settings)) return false;
	const auto Mouse = FGameplayTag::RequestGameplayTag(TEXT("Input.Look"));
	const auto MoveTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Move"));
	const auto FocusTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Focus"));
	auto CheckMapping = [Settings](FGameplayTag Tag, FName Action)
	{
		int32 Count = 0;
		for (const auto& Mapping : Settings->InputDataMappings)
		{
			if (Mapping.InputAction && Mapping.InputAction->GetFName() == Action && Mapping.InputTagData == Tag) ++Count;
		}
		return Count == 1;
	};
	TestTrue(TEXT("Mouse look mapped once"), CheckMapping(Mouse, TEXT("IA_Look")));
	TestTrue(TEXT("Gamepad look mapped once"), CheckMapping(Mouse, TEXT("IA_Look_Gamepad")));
	TestTrue(TEXT("Move mapped once"), CheckMapping(MoveTag, TEXT("IA_Move")));
	TestTrue(TEXT("Focus mapped once"), CheckMapping(FocusTag, TEXT("IA_Focus")));
	auto* Inputs = Owner->InputManagerComp;
	Inputs->InputSettingsConfig = Settings;
	auto* Enhanced = NewObject<UEnhancedInputComponent>(Owner);
	Inputs->InitPlayerInputSetUp(Enhanced);
	// 手柄与鼠标共用 Input.Look，通过真实动作绑定检查手柄识别。
	auto StickLook = [Enhanced](double X, double Y = 0.)
	{
		struct FTestAction : FInputActionInstance
		{
			FTestAction(const UInputAction* Action, FVector2D Axis) : FInputActionInstance(Action)
			{
				TriggerEvent = ETriggerEvent::Triggered;
				Value = FInputActionValue(Axis);
			}
		};
		for (const auto& Binding : Enhanced->GetActionEventBindings())
		{
			const auto* Action = Binding->GetAction();
			if (Action && Action->GetFName() == TEXT("IA_Look_Gamepad") && Binding->GetTriggerEvent() == ETriggerEvent::Triggered)
			{
				Binding->Execute(FTestAction(Action, FVector2D(X, Y)));
			}
		}
	};
	auto Look = [Inputs](FGameplayTag Tag, double X, double Y = 0., ETriggerEvent Event = ETriggerEvent::Triggered)
	{
		Inputs->InjectInput(Tag, Event, FInputActionValue(FVector2D(X,Y)), false);
	};
	const FRotator InitialInput = Player->RotationInput;
	Inputs->DisableInput(Mouse, ETriggerEvent::Triggered, Owner);
	Look(Mouse, 60);
	TestTrue(TEXT("Blocked input ignored"), Focus->GetFocusTarget() == First);
	Inputs->ClearInputDisablesBySource(Owner);
	Look(Mouse, 45, 90);
	TestTrue(TEXT("No candidate along downward gesture"), Focus->GetFocusTarget() == First);
	Look(Mouse, 0, 0, ETriggerEvent::Completed);
	Look(Mouse, 18);
	TestTrue(TEXT("Small movement below threshold"), Focus->GetFocusTarget() == First);
	Focus->FocusConfig.SwitchCooldown = 0.f;
	Look(Mouse, 18);
	TestTrue(TEXT("Mouse switches right"), Focus->GetFocusTarget() == Second && Marker->GetAttachParent() == Second->GetRootComponent());
	Look(Mouse, -60);
	TestTrue(TEXT("Single mouse gesture switches once"), Focus->GetFocusTarget() == Second);
	Look(Mouse, 0, 0, ETriggerEvent::Completed);
	Look(Mouse, -60);
	TestTrue(TEXT("Mouse switches left"), Focus->GetFocusTarget() == First);
	StickLook(65);
	TestTrue(TEXT("Stick switches right"), Focus->GetFocusTarget() == Second);
	StickLook(-65);
	TestTrue(TEXT("Stick requires recentering"), Focus->GetFocusTarget() == Second);
	StickLook(0, 20);
	StickLook(-65);
	TestTrue(TEXT("Vertical deflection does not rearm stick"), Focus->GetFocusTarget() == Second);
	StickLook(0);
	StickLook(-65);
	TestTrue(TEXT("Stick switches left"), Focus->GetFocusTarget() == First);
	Second->SetActorLocation(Eye + View.RotateVector(FVector(600, 0, 180)));
	Look(Mouse, 0, 0, ETriggerEvent::Completed);
	Look(Mouse, 0, -40);
	TestTrue(TEXT("Mouse switches up"), Focus->GetFocusTarget() == Second);
	StickLook(0);
	StickLook(0, 60);
	TestTrue(TEXT("Stick switches down"), Focus->GetFocusTarget() == First);
	Second->SetActorLocation(Eye + View.RotateVector(FVector(600, 180, 180)));
	Look(Mouse, 0, 0, ETriggerEvent::Completed);
	Look(Mouse, 24, 0);
	Look(Mouse, 0, -24);
	TestTrue(TEXT("Combined diagonal mouse travel crosses threshold"), Focus->GetFocusTarget() == Second);
	StickLook(0);
	StickLook(-30, 30);
	TestTrue(TEXT("Diagonal stick magnitude crosses threshold"), Focus->GetFocusTarget() == First);
	TestTrue(TEXT("Locked look only switches targets"), Player->RotationInput.Equals(InitialInput));
	Inputs->InjectInput(FocusTag, ETriggerEvent::Started, FInputActionValue(true), false);
	TestTrue(TEXT("Started does not double toggle"), Focus->IsFocusing());
	Inputs->InjectInput(FocusTag, ETriggerEvent::Triggered, FInputActionValue(true), false);
	TestFalse(TEXT("Focus input unlocks"), Focus->IsFocusing());
	// 用控制器自身的单位输入校准，兼容项目启用的旧版视角灵敏度与俯仰反向设置。
	Player->AddYawInput(1.f);
	Player->AddPitchInput(1.f);
	const FRotator UnitInput = Player->RotationInput - InitialInput;
	Player->RotationInput = InitialInput;
	TestTrue(TEXT("Look enabled on both axes"), UnitInput.Yaw != 0. && UnitInput.Pitch != 0.);
	Look(Mouse, 2, -1);
	TestFalse(TEXT("Look cannot start focus"), Focus->IsFocusing());
	TestTrue(TEXT("Mouse rotates freely"), (Player->RotationInput - InitialInput).Equals(
		FRotator(-UnitInput.Pitch, 2 * UnitInput.Yaw, 0), 0.001));
	Player->RotationInput = InitialInput;
	StickLook(60, 30);
	TestTrue(TEXT("Stick uses frame time"), (Player->RotationInput - InitialInput).Equals(
		FRotator(30 * UnitInput.Pitch, 60 * UnitInput.Yaw, 0) * World->GetDeltaSeconds(), 0.001));
	Player->RotationInput = InitialInput;
	Inputs->InjectInput(FocusTag, ETriggerEvent::Triggered, FInputActionValue(true), false);
	TestTrue(TEXT("Focus input reacquires"), Focus->IsFocusing());
	Player->SetControlRotation(FRotator(30, 90, 0));
	Owner->ConsumeMovementInputVector();
	Look(MoveTag, 0, 1);
	TestTrue(TEXT("Forward uses yaw only"), Owner->ConsumeMovementInputVector().Equals(FVector::RightVector, 0.001));
	Look(MoveTag, 1, 1);
	TestTrue(TEXT("Diagonal movement normalized"), Owner->ConsumeMovementInputVector().Equals(
		FVector(-1, 1, 0).GetSafeNormal(), 0.001));
	return true;
}
#endif
