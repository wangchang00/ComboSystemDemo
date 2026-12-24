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
	// 固定深度下验证水平半径、竖直半高和贴身滞后上限，不受镜头转动影响。
	FFocusVirtualTarget Probe;
	const FVector2D FrameSize(1000., 500.);
	const FVector ProbePoint(70., 0., 45.);
	for (int32 Index = 0; Index < 120; ++Index)
	{
		Probe.Update(ProbePoint, FrameSize, 500., Follow, 1.f / 60.f);
	}
	TestTrue(TEXT("Fixed depth filters exactly the excess on both axes"),
		Probe.Location.Equals(FVector(30., 0., 20.), 0.001));
	Probe.Update(ProbePoint, FrameSize, 60., Follow, 1.f / 60.f);
	TestTrue(TEXT("Close target lag limited to one quarter of distance"),
		FMath::IsNearlyEqual(FVector::Dist2D(ProbePoint, Probe.Location), 15., 0.001));
	const FVector EnemyStart = Enemy->GetActorLocation();
	const auto ReturnToCenter = [&]()
	{
		Enemy->SetActorLocation(EnemyStart);
		Follow.bUseDeadZone = false;
		for (int32 Index = 0; Index < 120; ++Index) Update();
		Follow.bUseDeadZone = true;
		// 等待软区响应系数回落，确保不同试验以相同的速度状态起步。
		for (int32 Index = 0; Index < 60; ++Index) Update();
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
	TestTrue(TEXT("Virtual target starts moving after horizontal exit"), SoftStep > 0.001);
	const auto* Modify = Manager->GetFocusCameraModify();
	if (!TestNotNull(TEXT("Active virtual target"), Modify->GetVirtualTarget())) return false;
	const auto Virtual = [&]() { return Modify->GetVirtualTarget()->Location; };
	for (int32 Index = 0; Index < 180; ++Index) Update();
	const auto Filtered = Update();
	const auto* State = Modify->GetVirtualTarget();
	const double Lag = FVector::Dist2D(State->Location, Enemy->GetActorLocation());
	// 镜头转动会改变参考深度，扩大的死区允许静止目标留在内部。
	AddInfo(FString::Printf(TEXT("Virtual target: lag %.3f cm, radius %.3f cm"), Lag, State->DeadExtent.X));
	TestTrue(TEXT("Dynamic lag settles inside the dead radius"),
		Lag > 0. && Lag <= State->DeadExtent.X + 0.001 && State->Velocity.IsNearlyZero(0.01));
	const FVector2D Projected = Screen(Filtered, Virtual());
	TestTrue(TEXT("Both screen coordinates follow the same virtual target"),
		Projected.Equals(T, 0.003) && FMath::Abs(Screen(Filtered, Start).X - P.X) < 0.003);

	ReturnToCenter();
	Follow.SoftX = 0.06f;
	Enemy->SetActorLocation(EnemyStart + PerX * 0.07);
	const auto Fast = Update();
	TestTrue(TEXT("Tighter soft zone catches up faster"), Fast.Rotation.Yaw - Stable.Rotation.Yaw > SoftStep);
	Follow.SoftX = 0.1f;
	const FVector Entry = Virtual();
	Enemy->SetActorLocation(Entry);
	Update();
	const FVector Coast = Virtual();
	Update();
	const double FirstCoast = FVector::DotProduct(Coast - Entry, Right);
	const double SecondCoast = FVector::DotProduct(Virtual() - Coast, Right);
	TestTrue(TEXT("Virtual target coasts then decays inside dead zone"),
		FirstCoast > SecondCoast && SecondCoast > 0. &&
		FMath::IsNearlyEqual(SecondCoast / FirstCoast, FMath::Exp(-double(Follow.DeadZoneDecaySpeed) / 60.), 0.001));
	for (int32 Index = 0; Index < 120; ++Index) Update();
	const auto Stopped = Update();
	TestTrue(TEXT("Inertia settles without sustained drift"), SamePose(Stopped, Update()));

	ReturnToCenter();
	Follow.SoftTransitionSpeed = Follow.DeadZoneDecaySpeed = 0.f;
	Follow.SoftX = 0.06f;
	Enemy->SetActorLocation(EnemyStart + PerX * 0.07);
	const auto Instant = Update();
	TestTrue(TEXT("Soft transition smooths target input"), Instant.Rotation.Yaw > Fast.Rotation.Yaw);
	const FVector Frozen = Virtual();
	Enemy->SetActorLocation(Frozen);
	const auto Continued = Update();
	TestTrue(TEXT("Zero decay freezes input but lets the pose converge"),
		Virtual().Equals(Frozen, 0.001) && Continued.Rotation.Yaw > Instant.Rotation.Yaw);

	Follow = FFocusFollowConfig{};
	for (const int32 Rate : {30, 60, 120})
	{
		ReturnToCenter();
		Follow.DeadZoneDecaySpeed = 0.5f;
		Enemy->SetActorLocation(EnemyStart + PerX * 0.17);
		Update(1.f / Rate);
		const FVector Origin = Virtual();
		Enemy->SetActorLocation(Origin);
		for (int32 Index = 0; Index < Rate * 2; ++Index) Update(1.f / Rate);
		const auto* End = Modify->GetVirtualTarget();
		TestTrue(FString::Printf(TEXT("Bounded virtual target coast at %d fps"), Rate),
			End && FVector::Dist2D(Origin, End->Location) <= End->DeadExtent.X + 0.001);
	}
	Follow = FFocusFollowConfig{};
	ReturnToCenter();
	Enemy->SetActorLocation(EnemyStart + PerY * 0.08);
	const auto Vertical = Update();
	TestTrue(TEXT("Vertical exit moves virtual height and pitch"),
		Virtual().Z > EnemyStart.Z && Vertical.Rotation.Pitch > Stable.Rotation.Pitch);
	ReturnToCenter();
	Hero->SetActorLocation(Start + FVector(25., 0., 12.));
	const auto Moving = Update();
	TestTrue(TEXT("Spring smooths virtual pivot"), Moving.Location.X > Stable.Location.X
		&& Moving.Location.X < Stable.Location.X + 10.);
	for (int32 Index = 0; Index < 120; ++Index) Update();
	const auto PivotMoved = Update();
	TestTrue(TEXT("Virtual pivot follows excess and recomputes the entire pose"),
		!SamePose(PivotMoved, Stable) && Virtual().Equals(EnemyStart, 0.001)
		&& Screen(PivotMoved, EnemyStart).Equals(T, 0.003));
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
	// 等进入构图完成，再单独验证默认解锁曲线。
	Update(Settings.LockDuration);
	Config.BlendSpeed = 10.f;
	Focus->StopFocus();
	const auto Leaving = Update();
	TestTrue(TEXT("Smooth exit"), !Leaving.Location.Equals(Free.Location, 1.) && !Leaving.Location.Equals(Reverse.Location, 1.));
	for (int32 Index = 0; Index < 90; ++Index) Update();
	TestTrue(TEXT("Back to free camera"), Update().Location.Equals(Free.Location, 0.1));

	// 从相同自由机位进入，分别验证两条独立曲线、端点和打断时的连续性。
	Settings.LockDuration = 0.5f;
	Settings.UnlockDuration = 0.25f;
	Settings.LockCurve.GetRichCurve()->AddKey(0.5f, 0.25f);
	Settings.UnlockCurve.GetRichCurve()->AddKey(0.5f, 0.75f);
	if (!Focus->SetFocusTarget(Enemy)) return false;
	const auto QuarterPose = Update(0.25f);
	const double QuarterYaw = FMath::FindDeltaAngleDegrees(Free.Rotation.Yaw, Reverse.Rotation.Yaw) * 0.25;
	TestTrue(TEXT("Lock custom curve at half time"), FMath::IsNearlyEqual(
		FMath::FindDeltaAngleDegrees(Free.Rotation.Yaw, QuarterPose.Rotation.Yaw), QuarterYaw, 0.001));
	TestTrue(TEXT("Lock reaches composition on time"), SamePose(Update(0.25f), Reverse));
	Focus->StopFocus();
	TestTrue(TEXT("Independent unlock curve"), SamePose(Update(0.125f), QuarterPose));
	if (!Focus->SetFocusTarget(Enemy)) return false;
	TestTrue(TEXT("Relock starts at current exit pose"), SamePose(Update(0.f), QuarterPose));
	Focus->StopFocus();
	TestTrue(TEXT("Interrupted entry keeps pose"), SamePose(Update(0.f), QuarterPose));
	TestTrue(TEXT("Unlock reaches free pose on time"), SamePose(Update(0.25f), Free));
	Settings.LockDuration = Settings.UnlockDuration = 0.f;
	if (!Focus->SetFocusTarget(Enemy)) return false;
	TestTrue(TEXT("Zero duration lock"), SamePose(Update(0.f), Reverse));
	Focus->StopFocus();
	TestTrue(TEXT("Zero duration unlock"), SamePose(Update(0.f), Free));

	// 复现贴身绕行后停步，同时比较开启和关闭过滤时的最终机位。
	Settings = FFocusCameraConfig{};
	Config.ArmLength = 151.f;
	Config.MaxOrbit = 35.5f;
	Config.Separation = 0.2354f;
	Config.TargetHeight = 39.f;
	Config.TargetY = 0.4349f;
	Follow.DeadX = 0.0186f;
	Follow.DeadY = 0.0294f;
	Arm->bDoCollisionTest = false;
	Enemy->SetActorLocation(Start);
	Hero->SetActorLocation(Start - FVector(61., 0., 0.));
	if (!TestTrue(TEXT("Relock at close range"), Focus->SetFocusTarget(Enemy))) return false;
	for (int32 Index = 0; Index < 120; ++Index) Update();
	for (int32 Index = 1; Index <= 90; ++Index)
	{
		Hero->SetActorLocation(Start - FRotator(0., Index * 2., 0.).Vector() * 61.);
		Update();
	}
	for (int32 Index = 0; Index < 180; ++Index) Update();
	const auto Close = Update();
	const auto* Rest = Modify->GetVirtualTarget();
	TestTrue(TEXT("Stationary enemy keeps the same world anchor during orbit"),
		Rest && Rest->Location.Equals(Start, 0.01));
	// 主角死区内允许残留位置差，因此只关掉敌人死区来比较构图。
	Follow.DeadX = Follow.DeadY = 0.f;
	for (int32 Index = 0; Index < 120; ++Index) Update();
	const auto Reference = Update();
	TestTrue(TEXT("Close orbit settles to full pose without a frozen axis"), SamePose(Close, Reference));
	Follow.bUseDeadZone = false;
	Update();
	TestNull(TEXT("Disabled filter releases anchor"), Modify->GetVirtualTarget());

	// 极坐标过渡只改变虚拟构图输入，锁定引用立即更新。
	Hero->SetActorLocation(Start);
	Enemy->SetActorLocation(Start + FVector(400., 0., 0.));
	auto* Other = World->SpawnActor<AWcCharacter>(Start - FVector(600., 0., 0.), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Second switch target"), Other)) return false;
	ON_SCOPE_EXIT { if (IsValid(Other)) Other->Destroy(); };
	Settings = FFocusCameraConfig{};
	Settings.SwitchDuration = 0.5f;
	Follow.bUseDeadZone = false;
	Update();
	Other->SetActorLocation(Start + FVector(-600., 0., 100.));
	if (!TestTrue(TEXT("Switch to opposite target"), Focus->SetFocusTarget(Other))) return false;
	Update(0.125f);
	if (!TestTrue(TEXT("Immediate selection, delayed framing"),
		Focus->GetFocusTarget() == Other && Modify->IsSwitchingTarget())) return false;
	TestTrue(TEXT("Default smoothstep at quarter time"),
		FMath::IsNearlyEqual(FVector::Dist2D(Start, Virtual()), 431.25, 0.01));
	Update(0.125f);
	const FVector Mid = Virtual() - Start;
	TestTrue(TEXT("Opposite targets pass around the player at interpolated radius and height"),
		FMath::Abs(Mid.X) < 0.01 && FMath::Abs(FMath::Abs(Mid.Y) - 500.) < 0.01 && FMath::Abs(Mid.Z - 50.) < 0.01);
	if (!TestTrue(TEXT("Retarget during arc"), Focus->SetFocusTarget(Enemy))) return false;
	Update(0.f);
	TestTrue(TEXT("Retarget starts from current virtual point"),
		Modify->IsSwitchingTarget() && Virtual().Equals(Start + Mid, 0.01));
	Update(0.5f);
	TestFalse(TEXT("Arc completes on time"), Modify->IsSwitchingTarget());

	// 170° 到 -170° 只转 20°。自定义曲线在半程时输出四分之一进度。
	auto Polar = [](double Yaw, double Radius) { return FRotator(0., Yaw, 0.).Vector() * Radius; };
	Enemy->SetActorLocation(Start + Polar(170., 400.));
	Other->SetActorLocation(Start + Polar(-170., 600.));
	Update();
	auto* Curve = Settings.SwitchCurve.GetRichCurve();
	Curve->AddKey(0.f, 0.f);
	Curve->AddKey(0.5f, 0.25f);
	Curve->AddKey(1.f, 1.f);
	if (!TestTrue(TEXT("Select target across wrap"), Focus->SetFocusTarget(Other))) return false;
	Update(0.25f);
	TestTrue(TEXT("Curve uses short arc across signed yaw boundary"),
		Modify->IsSwitchingTarget() && Virtual().Equals(Start + Polar(175., 450.), 0.01));
	const FVector NewCenter = Start + FVector(15., 10., 0.);
	Hero->SetActorLocation(NewCenter);
	Other->SetActorLocation(NewCenter + Polar(178., 800.));
	Update(0.f);
	TestTrue(TEXT("Arc tracks moving player and destination"),
		Modify->IsSwitchingTarget() && Virtual().Equals(NewCenter + Polar(172., 500.), 0.01));
	Focus->StopFocus();
	Update();
	TestFalse(TEXT("Unlock cancels switching"), Modify->IsSwitchingTarget());
	Enemy->SetActorLocation(NewCenter + FVector(0., 400., 0.));
	if (!Focus->SetFocusTarget(Enemy)) return false;
	Update();
	TestFalse(TEXT("Initial lock has no arc"), Modify->IsSwitchingTarget());
	Settings.SwitchDuration = 0.f;
	if (!Focus->SetFocusTarget(Other)) return false;
	Update();
	TestFalse(TEXT("Zero duration skips arc"), Modify->IsSwitchingTarget());
	return true;
}
#endif
