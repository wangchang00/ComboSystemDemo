#include "FocusCameraModify.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "FocusComponent.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "WcCameraManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFocusCameraFramingTest, "GameAnimationSample.Camera.Framing",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FFocusCameraFramingTest::RunTest(const FString& Parameters)
{
	auto* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = LoadClass<AGameModeBase>(nullptr, TEXT("/Game/Blueprints/GM_Sandbox.GM_Sandbox_C"));
	if (!World || !TestNotNull(TEXT("Sandbox game mode"), Mode)) return false;
	const auto* Defaults = Mode->GetDefaultObject<AGameModeBase>();
	const FVector Start(0, 0, 12000);
	auto* PC = World->SpawnActor<APlayerController>(Defaults->PlayerControllerClass);
	// 只验证相机，不启动此测试角色的动作匹配数据库和动画状态机。
	FActorSpawnParameters SpawnParams;
	SpawnParams.CustomPreSpawnInitialization = [](AActor* Actor)
	{
		CastChecked<AWcPlayerCharacter>(Actor)->GetMesh()->SetAnimInstanceClass(nullptr);
	};
	auto* Hero = World->SpawnActor<AWcPlayerCharacter>(Defaults->DefaultPawnClass, Start, FRotator::ZeroRotator, SpawnParams);
	auto* Enemy = World->SpawnActor<AWcCharacter>(Start + FVector(400, 0, 0), FRotator::ZeroRotator);
	auto* Wall = World->SpawnActor<AActor>();
	ON_SCOPE_EXIT
	{
		if (Hero) Hero->FocusComponent->StopFocus();
		if (PC) PC->Destroy();
		if (Hero) Hero->Destroy();
		if (Enemy) Enemy->Destroy();
		if (Wall) Wall->Destroy();
	};
	if (!TestTrue(TEXT("Spawn actors"), PC && Hero && Enemy && Wall)) return false;
	auto* Manager = Cast<AWcCameraManager>(PC->PlayerCameraManager);
	auto* Arm = Hero->FindComponentByClass<USpringArmComponent>();
	auto* Camera = Hero->FindComponentByClass<UCameraComponent>();
	if (!TestTrue(TEXT("Use actual sandbox camera rig"), Manager && Camera && Arm && Camera->GetAttachParent() == Arm)) return false;
	// 独立生成的测试控制器没有本地玩家，必须显式让引擎在本进程计算 POV。
	Manager->bUseClientSideCameraUpdates = false;
	PC->Possess(Hero);
	PC->SetViewTarget(Hero);
	PC->SetControlRotation(FRotator(-10, 0, 0));
	const auto BaseRotation = PC->GetControlRotation();
	auto* Focus = Hero->FocusComponent.Get();
	auto& Settings = Focus->FocusCameraConfig;
	// 下面的固定投影断言使用标准参数，不能随设计师在主角蓝图里的调参而改变。
	Settings = FFocusCameraConfig{};
	auto& Config = Settings.Framing;
	const float ArmBefore = Arm->TargetArmLength;
	const FVector SocketBefore = Arm->SocketOffset;
	auto Update = [Manager](float Dt = 1.f / 60.f)
	{
		Manager->UpdateCamera(Dt);
		return Manager->GetCameraCacheView();
	};
	// 用最终 POV 独立投影到标准画面，不读取求解器内部状态。
	auto Screen = [](const FMinimalViewInfo& View, const FVector& Position)
	{
		const FVector Local = View.Rotation.UnrotateVector(Position - View.Location);
		const auto Projection = View.CalculateProjectionMatrix();
		return FVector2D(0.5 + 0.5 * Local.Y * Projection.M[0][0] / Local.X,
			0.5 - 0.5 * Local.Z * Projection.M[1][1] / Local.X);
	};
	const auto Free = Update();
	if (!TestTrue(TEXT("Lock actual blueprint"), Focus->SetFocusTarget(Enemy) && Config.bEnabled)) return false;
	const auto First = Update();
	TestTrue(TEXT("Entry speed limit"), FMath::Abs(FMath::FindDeltaAngleDegrees(Free.Rotation.Yaw, First.Rotation.Yaw)) <= 7.01);
	for (int32 Index = 0; Index < 120; ++Index) Update();
	const auto Settled = Update();
	const auto P = Screen(Settled, Hero->GetActorLocation());
	const auto T = Screen(Settled, Enemy->GetActorLocation());
	AddInfo(FString::Printf(TEXT("400 cm: P=(%.3f, %.3f) T=(%.3f, %.3f) yaw=%.2f pitch=%.2f"),
		P.X, P.Y, T.X, T.Y, Settled.Rotation.Yaw, Settled.Rotation.Pitch));
	TestTrue(TEXT("Two screen anchors"), FMath::Abs(P.X - 0.42) < 0.003 && FMath::Abs(T.X - 0.56) < 0.003
		&& FMath::Abs(T.Y - 0.36) < 0.003);
	TestTrue(TEXT("Controller and blueprint arm unchanged"), PC->GetControlRotation().Equals(BaseRotation)
		&& ArmBefore == Arm->TargetArmLength && SocketBefore.Equals(Arm->SocketOffset));

	auto& Follow = Settings.Follow;
	const FVector EnemyStart = Enemy->GetActorLocation();
	const auto ReturnToCenter = [&]()
	{
		Enemy->SetActorLocation(EnemyStart);
		Follow.bUseDeadZone = false;
		for (int32 Index = 0; Index < 120; ++Index) Update();
		Follow.bUseDeadZone = true;
		return Update();
	};
	const auto Stable = ReturnToCenter();
	const FVector Right = Stable.Rotation.RotateVector(FVector::RightVector);
	const FVector Up = Stable.Rotation.RotateVector(FVector::UpVector);
	const double Depth = Stable.Rotation.UnrotateVector(EnemyStart - Stable.Location).X;
	const FVector PerX = Right * (2. * Depth / Stable.CalculateProjectionMatrix().M[0][0]);
	const FVector PerY = Up * (2. * Depth / Stable.CalculateProjectionMatrix().M[1][1]);
	auto SamePose = [](const FMinimalViewInfo& A, const FMinimalViewInfo& B)
	{
		return A.Location.Equals(B.Location, 0.001) && A.Rotation.Equals(B.Rotation, 0.0001);
	};
	Enemy->SetActorLocation(EnemyStart + PerX * 0.03 + PerY * 0.04);
	Hero->SetActorLocation(Start + FVector(6., 7., 5.));
	for (int32 Index = 0; Index < 60; ++Index) Update();
	TestTrue(TEXT("Player and target can move inside dead zones without moving the view"), SamePose(Update(), Stable));
	Hero->SetActorLocation(Start);
	Enemy->SetActorLocation(EnemyStart + PerX * 0.07);
	const auto Soft = Update();
	const double SoftStep = FMath::Abs(Soft.Rotation.Yaw - Stable.Rotation.Yaw);
	TestTrue(TEXT("Soft horizontal follow leaves pitch alone"), SoftStep > 0.001
		&& FMath::Abs(Soft.Rotation.Pitch - Stable.Rotation.Pitch) < 0.0001);
	for (int32 Index = 0; Index < 180; ++Index) Update();
	const double Edge = Screen(Update(), Enemy->GetActorLocation()).X;
	AddInfo(FString::Printf(TEXT("Dead zone right edge X %.4f, settled %.4f"), T.X + Follow.DeadX, Edge));
	TestTrue(TEXT("Correct only the excess beyond the dead zone"), FMath::Abs(Edge - T.X - Follow.DeadX) < 0.003);
	ReturnToCenter();
	Follow.SoftX = 0.06f;
	Enemy->SetActorLocation(EnemyStart + PerX * 0.07);
	const auto Fast = Update();
	TestTrue(TEXT("Same error outside the soft zone follows faster"), FMath::Abs(Fast.Rotation.Yaw - Stable.Rotation.Yaw) > SoftStep);
	Follow.SoftX = 0.1f;
	Enemy->SetActorLocation(EnemyStart);
	TestTrue(TEXT("No residual angular drift on reentry"), SamePose(Fast, Update()));
	ReturnToCenter();
	Enemy->SetActorLocation(EnemyStart + PerY * 0.08);
	const auto Vertical = Update();
	TestTrue(TEXT("Vertical correction independent of yaw"), Vertical.Rotation.Pitch > Stable.Rotation.Pitch
		&& FMath::Abs(Vertical.Rotation.Yaw - Stable.Rotation.Yaw) < 0.0001);
	ReturnToCenter();
	Hero->SetActorLocation(Start + FVector(25., 0., 12.));
	const auto Moving = Update();
	TestTrue(TEXT("Spring smooths virtual pivot"), Moving.Location.X > Stable.Location.X
		&& Moving.Location.X < Stable.Location.X + 10.);
	for (int32 Index = 0; Index < 120; ++Index) Update();
	TestTrue(TEXT("Virtual pivot follows only excess movement"), Update().Location.Equals(Stable.Location + FVector(10., 0., 4.), 0.05));
	Hero->SetActorLocation(Start);
	ReturnToCenter();
	Follow.bUseDeadZone = false;
	Hero->SetActorLocation(Start + FVector(10., 0., 0.));
	const auto SpringOnly = Update();
	TestTrue(TEXT("Position spring works without a player dead zone"), SpringOnly.Location.X > Stable.Location.X
		&& SpringOnly.Location.X < Stable.Location.X + 10.);
	Hero->SetActorLocation(Start);
	Follow.DampingRatio = 0.3f;
	Enemy->SetActorLocation(Start + FVector(120., 0., 0.));
	double LowestPitch = 0.;
	for (int32 Index = 0; Index < 60; ++Index)
	{
		LowestPitch = FMath::Min(LowestPitch, Update().Rotation.Pitch);
	}
	TestTrue(TEXT("Underdamped pitch respects the framing limit"),
		FMath::Abs(LowestPitch + Config.MaxDownAngle) < 0.05);
	Follow.DampingRatio = 1.f;
	ReturnToCenter();
	Follow.bUseDeadZone = false;

	// 目标瞬移 90° 后，验证真实画面每帧都限速，且最后仍回到同一构图。
	for (const int32 Rate : {30, 60, 120})
	{
		Enemy->SetActorLocation(Start + (Rate == 60 ? FVector(400, 0, 0) : FVector(0, 400, 0)));
		auto Last = Manager->GetCameraCacheView();
		double Peak = 0.;
		for (int32 Step = 0; Step < Rate * 2; ++Step)
		{
			const auto Frame = Update(1.f / Rate);
			Peak = FMath::Max(Peak, FMath::Abs(FMath::FindDeltaAngleDegrees(Last.Rotation.Yaw, Frame.Rotation.Yaw)) * Rate);
			Last = Frame;
		}
		TestTrue(FString::Printf(TEXT("Bounded yaw at %d fps"), Rate), Peak <= Config.MaxYawRate + 0.1);
		TestTrue(FString::Printf(TEXT("Settles at %d fps"), Rate),
			FMath::Abs(Screen(Last, Enemy->GetActorLocation()).X - 0.56) < 0.003);
	}

	// 两个开关都关闭时保留原有的指数跟随和零速度立即对准语义。
	Follow.bUseSpring = false;
	Settings.YawSpeed = Settings.PitchSpeed = Config.BlendSpeed = Config.MaxYawRate = 0.f;
	auto At = [&](double Distance, double Height = 0.)
	{
		Enemy->SetActorLocation(Start + FVector(Distance, 0, Height));
		return Update();
	};
	const auto Near = At(120);
	const auto Far = At(800);
	const auto NearP = Screen(Near, Start);
	const auto NearT = Screen(Near, Start + FVector(120,0,0));
	AddInfo(FString::Printf(TEXT("120 cm: P=%.3f T=%.3f yaw=%.2f pitch=%.2f"),
		NearP.X, NearT.X, Near.Rotation.Yaw, Near.Rotation.Pitch));
	TestTrue(TEXT("Close spacing relaxes across center"), NearP.X < 0.5 && NearT.X > 0.5 && NearT.X - NearP.X < Config.Separation);
	TestTrue(TEXT("Orbit and pitch adapt"), Near.Rotation.Yaw < Settled.Rotation.Yaw && Settled.Rotation.Yaw < Far.Rotation.Yaw
		&& Near.Rotation.Pitch < Far.Rotation.Pitch && FMath::Abs(Near.Rotation.Yaw) <= Config.MaxOrbit + 0.01);
	TestTrue(TEXT("High enemy tilts up"), At(250, 200).Rotation.Pitch > 0.);
	const auto BeforeCross = At(150);
	TestTrue(TEXT("Hold through crossing"), At(-30).Rotation.Equals(BeforeCross.Rotation));
	TestTrue(TEXT("Hysteresis holds"), At(-65).Rotation.Equals(BeforeCross.Rotation));
	Config.MaxYawRate = 420.f;
	const auto Resume = At(-100);
	TestTrue(TEXT("Bounded recovery"), FMath::IsNearlyEqual(FMath::Abs(FMath::FindDeltaAngleDegrees(
		BeforeCross.Rotation.Yaw, Resume.Rotation.Yaw)), 7., 0.01));
	Config.MaxYawRate = 0.f;
	Config.bMirror = true;
	Config.Separation = 0.2f;
	Config.CenterX = 0.48f;
	Config.TargetY = 0.46f;
	Config.TargetHeight = 25.f;
	const auto Reverse = At(400);
	const FFocusFramingGuides Guides(Config);
	const FVector2D TargetScreen = Screen(Reverse, Enemy->GetActorLocation() + FVector(0, 0, Config.TargetHeight));
	TestTrue(TEXT("Mirrored guide positions"), FMath::IsNearlyEqual(Guides.PlayerX(), 0.62, 0.0001)
		&& FMath::IsNearlyEqual(Guides.TargetX(), 0.42, 0.0001) && FMath::IsNearlyEqual(Guides.CenterX(), 0.52, 0.0001));
	TestTrue(TEXT("Final POV matches framing guides"), FMath::Abs(Screen(Reverse, Start).X - Guides.PlayerX()) < 0.003
		&& FMath::Abs(TargetScreen.X - Guides.TargetX()) < 0.003 && FMath::Abs(TargetScreen.Y - Guides.TargetY) < 0.003);

	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(10, 250, 250));
	Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Box->SetCollisionResponseToAllChannels(ECR_Ignore);
	Box->SetCollisionResponseToChannel(ECC_Camera, ECR_Block);
	Box->RegisterComponent();
	Wall->SetActorLocation(Start + FVector(-100, 0, 0));
	const auto Blocked = Update();
	TestTrue(TEXT("Actual camera trace stops at wall"), Reverse.Location.X < -120 && Blocked.Location.X > -90);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Config.BlendSpeed = 10.f;
	const auto Recover = Update();
	TestTrue(TEXT("Smooth wall recovery"), Recover.Location.X < Blocked.Location.X && Recover.Location.X > Reverse.Location.X);
	Config.bEnabled = false;
	TestTrue(TEXT("Off uses blueprint camera"), Update().Location.Equals(Free.Location, 0.1) && Focus->IsFocusing());
	Config.bEnabled = true;
	Update();
	Config.BlendSpeed = 10.f;
	Focus->StopFocus();
	const auto Leaving = Update();
	TestTrue(TEXT("Smooth exit"), !Leaving.Location.Equals(Free.Location, 1.) && !Leaving.Location.Equals(Reverse.Location, 1.));
	for (int32 Index = 0; Index < 90; ++Index) Update();
	TestTrue(TEXT("Back to free camera"), Update().Location.Equals(Free.Location, 0.1));
	return true;
}
#endif
