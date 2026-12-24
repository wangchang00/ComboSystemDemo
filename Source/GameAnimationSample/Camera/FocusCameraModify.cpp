#include "FocusCameraModify.h"

#include "Camera/CameraComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "FocusComponent.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "SceneView.h"

namespace
{
	// 用本帧的投影矩阵取得水平、垂直半视场角正切。避免使用上一帧相机缓存。
	FVector2D GetFramingTangents(const AWcPlayerCharacter& Player, FMinimalViewInfo& View)
	{
		const auto* PC = Cast<APlayerController>(Player.GetController());
		const auto* Local = PC ? PC->GetLocalPlayer() : nullptr;
		if (Local && !View.bConstrainAspectRatio)
		{
			int32 Width = 0, Height = 0;
			PC->GetViewportSize(Width, Height);
			const FIntRect Rect(0, 0, FMath::RoundToInt(Width * Local->Size.X), FMath::RoundToInt(Height * Local->Size.Y));
			if (Rect.Width() > 0 && Rect.Height() > 0)
			{
				FSceneViewProjectionData Data;
				Data.SetViewRectangle(Rect);
				FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(View, Local->AspectRatioAxisConstraint, Rect, Data);
				return FVector2D(1. / Data.ProjectionMatrix.M[0][0], 1. / Data.ProjectionMatrix.M[1][1]);
			}
		}
		const FMatrix Projection = View.CalculateProjectionMatrix();
		return FVector2D(1. / Projection.M[0][0], 1. / Projection.M[1][1]);
	}

	struct FFramingPose
	{
		FRotator Rotation;
		FVector Offset;
	};

	// 玩家原点在臂轴正下方。相机局部 X 朝前、Y 朝右、Z 朝上。
	FFramingPose SolveFraming(const FFocusFramingConfig& Config, const FVector& ToTarget,
		double PlayerZ, double SocketZ, const FVector2D& TanHalfFov)
	{
		const double D = ToTarget.Size2D();
		const double TargetZ = PlayerZ + ToTarget.Z + Config.TargetHeight;
		const double Length = FMath::Max(100.f, Config.ArmLength);
		const FFocusFramingGuides Guides(Config);
		const double Gap = Guides.Gap;
		const double CenterBias = Guides.CenterBias;
		const double Slope = (1. - 2. * Guides.TargetY) * TanHalfFov.Y;
		const double Inclination = FMath::Atan(Slope);
		const double Height = (SocketZ + Slope * Length) * FMath::Cos(Inclination);
		const double MinPitch = -FMath::DegreesToRadians(FMath::Clamp(Config.MaxDownAngle, 0.f, 80.f));
		const double MaxPitch = FMath::DegreesToRadians(FMath::Clamp(Config.MaxUpAngle, 0.f, 80.f));

		// 固定绕转角后，俯仰由目标高度和屏幕 Y 解出。横向用两人的透视深度分别计算，
		// 求满足间隔所需的绕转角，不把世界坐标中点误作屏幕中点。
		double Low = 0., High = FMath::DegreesToRadians(FMath::Clamp(Config.MaxOrbit, 0.f, 80.f));
		double Orbit = 0., Pitch = 0., Lateral = 0., PlayerDepth = 0., TargetDepth = 0.;
		for (int32 Step = 0; Step < 14; ++Step)
		{
			Orbit = (Low + High) * 0.5;
			const double Forward = D * FMath::Cos(Orbit);
			Lateral = D * FMath::Sin(Orbit);
			const double Radius = FMath::Max(1., FMath::Sqrt(Forward * Forward + TargetZ * TargetZ));
			Pitch = FMath::Clamp(FMath::Atan2(TargetZ, Forward) - Inclination
				- FMath::Asin(FMath::Clamp(Height / Radius, -1., 1.)), MinPitch, MaxPitch);
			PlayerDepth = FMath::Max(1., Length + PlayerZ * FMath::Sin(Pitch));
			TargetDepth = FMath::Max(1., Length + Forward * FMath::Cos(Pitch) + TargetZ * FMath::Sin(Pitch));
			const double Required = TanHalfFov.X * ((Gap + 2. * CenterBias) * PlayerDepth
				+ (Gap - 2. * CenterBias) * TargetDepth);
			if (Lateral < Required) Low = Orbit;
			else High = Orbit;
		}

		// 贴身或达到绕转上限时缩小间隔。横移保持在双方之间，避免将两人推至同侧。
		const double Side = FMath::Clamp(PlayerDepth * (Lateral + 4. * TanHalfFov.X * CenterBias * TargetDepth)
			/ (PlayerDepth + TargetDepth), Lateral * 0.05, Lateral * 0.95);
		const double Sign = Guides.Sign;
		return {FRotator(FMath::RadiansToDegrees(Pitch), ToTarget.Rotation().Yaw - Sign * FMath::RadiansToDegrees(Orbit), 0.),
			FVector(-Length, Sign * Side, SocketZ)};
	}

	double FollowAlpha(float Speed, float DeltaTime)
	{
		return Speed > 0.f ? 1. - FMath::Exp(-double(Speed) * DeltaTime) : 1.;
	}

	// 虚拟目标在水平面和竖直轴分别过滤位移，不对求解后的机位分轴裁剪。
	FVector FilterTargetDelta(const FVector& Delta, FVector& Velocity, double& Response,
		double Dead, double Soft, const FFocusFollowConfig& Follow, float Dt)
	{
		const double Distance = Delta.Size();
		const double Strength = Soft > Dead ? FMath::SmoothStep(Dead, Soft, Distance) : 1.;
		Response = FMath::Lerp(Response, FMath::Lerp(0.4, 1., Strength), FollowAlpha(Follow.SoftTransitionSpeed, Dt));
		if (Dead <= UE_SMALL_NUMBER || Dt <= 0.f)
		{
			Velocity = FVector::ZeroVector;
			return Delta;
		}

		if (Distance > Dead)
		{
			// 只追赶越界部分。将 60 Hz 下的追赶比例折算到当前帧，软区外限制最大滞后。
			const double Alpha = 1. - FMath::Pow(1. - Response, 60. * Dt);
			const double Travel = FMath::Max(Distance - Soft, (Distance - Dead) * Alpha);
			const FVector Step = Delta * (Travel / Distance);
			Velocity = Step / Dt;
			return Step;
		}

		const double Decay = Follow.DeadZoneDecaySpeed;
		if (Decay <= 0. || Velocity.IsNearlyZero(0.01))
		{
			Velocity = FVector::ZeroVector;
			return FVector::ZeroVector;
		}
		// 速度积分的剩余行程不超过死区半径，并限制在实际目标周围，防止急停后反向追赶。
		Velocity = Velocity.GetClampedToMaxSize(Dead * Decay);
		const double Alpha = FollowAlpha(Follow.DeadZoneDecaySpeed, Dt);
		const FVector Step = Velocity * (Alpha / Decay);
		Velocity *= 1. - Alpha;
		if ((Delta - Step).SizeSquared() > Dead * Dead)
		{
			Velocity = FVector::ZeroVector;
			return Delta - (Delta - Step).GetClampedToMaxSize(Dead);
		}
		return Step;
	}

	// 输入相对误差，返回这一帧的位移。旋转先取最短角差，避免在 ±180° 处绕远。
	double FollowStep(double Error, double& Velocity, const FFocusFollowConfig& Follow, float Hz,
		float ExpSpeed, float Dt)
	{
		if (FMath::Abs(Error) < 1.e-6 && FMath::Abs(Velocity) < 1.e-4)
		{
			Velocity = 0.;
			return 0.;
		}
		if (!Follow.bUseSpring)
		{
			Velocity = 0.;
			return Error * FollowAlpha(ExpSpeed, Dt);
		}
		const float Frequency = FMath::Clamp(Hz, 0.1f, 20.f);
		const float Damping = FMath::Clamp(Follow.DampingRatio, 0.1f, 3.f);
		// 引擎弹簧使用指数近似，低帧率和高频率下细分步长，避免大步长导致失稳。
		const float Time = FMath::Clamp(Dt, 0.f, 0.25f);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Time * UE_TWO_PI * Frequency));
		double Step = 0.;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			FMath::SpringDamper(Step, Velocity, Error, 0., Time / Steps, Frequency, Damping);
		}
		return Step;
	}

	bool ChangedComposition(const FFocusFramingConfig& A, const FFocusFramingConfig& B)
	{
		return A.bMirror != B.bMirror || A.CenterX != B.CenterX || A.Separation != B.Separation
			|| A.TargetY != B.TargetY || A.TargetHeight != B.TargetHeight || A.ArmLength != B.ArmLength
			|| A.MaxOrbit != B.MaxOrbit || A.MaxDownAngle != B.MaxDownAngle || A.MaxUpAngle != B.MaxUpAngle;
	}
}

void FFocusVirtualTarget::Update(const FVector& Actual, const FVector2D& FrameSize, double Distance,
	const FFocusFollowConfig& Follow, float Dt)
{
	// 贴身时限制水平滞后，避免虚拟目标越过虚拟支点或显著扭曲双方方位。
	DeadExtent = FrameSize * Follow.DeadExtent();
	SoftExtent = FrameSize * Follow.SoftExtent();
	SoftExtent.X = FMath::Min(SoftExtent.X, Distance * 0.25);
	DeadExtent.X = FMath::Min(DeadExtent.X, SoftExtent.X);

	const FVector Delta = Actual - Location;
	FVector XYVelocity(Velocity.X, Velocity.Y, 0.);
	FVector ZVelocity(0., 0., Velocity.Z);
	Location += FilterTargetDelta(FVector(Delta.X, Delta.Y, 0.), XYVelocity, Response.X,
		DeadExtent.X, SoftExtent.X, Follow, Dt);
	Location += FilterTargetDelta(FVector(0., 0., Delta.Z), ZVelocity, Response.Y,
		DeadExtent.Y, SoftExtent.Y, Follow, Dt);
	Velocity = XYVelocity + ZVelocity;
}

void UFocusCameraModify::UpdateControlRotation(const AWcPlayerCharacter& Player, float DeltaTime,
	FRotator& OutViewRotation, FRotator& OutDeltaRot) const
{
	const auto* Focus = Player.FocusComponent.Get();
	if (!IsValid(Focus) || !Focus->FocusCameraConfig.bEnabled)
	{
		return;
	}

	const AActor* Target = Focus->GetFocusTarget();
	if (!IsValid(Target) || Target->IsActorBeingDestroyed())
	{
		return;
	}

	const auto& Config = Focus->FocusCameraConfig;
	// 只接管锁定期间的水平和俯仰输入，保留 Roll。
	OutDeltaRot.Yaw = 0.;
	OutDeltaRot.Pitch = 0.;
	// 角色原点随胶囊体移动，避免 UI 挂点的动画抖动传递给镜头。
	const FVector Direction = Target->GetActorLocation() - Player.GetActorLocation();
	if (Direction.SizeSquared2D() <= FMath::Square(FMath::Max(0.f, Config.MinDistance)))
	{
		return;
	}

	const FRotator Aim = Direction.Rotation();
	const double Pitch = FMath::Clamp(Aim.Pitch - Config.DownAngle,
		-double(Config.MaxDownAngle), double(Config.MaxUpAngle));
	// 沿最短角度差跟随，跨越 ±180° 时避免反向绕圈。
	auto Follow = [DeltaTime](double Current, double Desired, float Speed)
	{
		const double Alpha = Speed > 0.f ? 1. - FMath::Exp(-Speed * DeltaTime) : 1.;
		return FRotator::NormalizeAxis(Current + FMath::FindDeltaAngleDegrees(Current, Desired) * Alpha);
	};
	OutViewRotation.Yaw = Follow(OutViewRotation.Yaw, Aim.Yaw, Config.YawSpeed);
	OutViewRotation.Pitch = Follow(OutViewRotation.Pitch, Pitch, Config.PitchSpeed);
}

void UFocusCameraModify::ResetFraming()
{
	Entering.Reset();
	Leaving.Reset();
	FramedPlayer.Reset();
	FramedTarget.Reset();
	SwitchArc.Reset();
	VirtualTarget = {};
	bFilteringTarget = false;
	PivotLag = PivotVelocity = OffsetVelocity = FVector::ZeroVector;
	YawVelocity = PitchVelocity = AcquireTime = 0.f;
	bHolding = false;
	CollisionFraction = 1.;
}

double UFocusCameraModify::FViewTransition::Advance(float Dt, float Duration, const FRuntimeFloatCurve& Curve)
{
	Elapsed += FMath::Max(0.f, Dt);
	if (Elapsed >= Duration - UE_SMALL_NUMBER) return 1.;
	if (Elapsed <= 0.) return 0.;
	const float Time = float(Elapsed / Duration);
	const FRichCurve* Keys = Curve.GetRichCurveConst();
	return Keys && Keys->GetNumKeys() ? FMath::Clamp(Keys->Eval(Time), 0.f, 1.f) : FMath::SmoothStep(0.f, 1.f, Time);
}

void UFocusCameraModify::UpdateSwitchArc(const FVector& Center, const FVector& Direction,
	const FFocusCameraConfig& Settings, float Dt)
{
	FSwitchArc& Arc = SwitchArc.GetValue();
	Arc.Elapsed += FMath::Max(0.f, Dt);
	if (Arc.Elapsed >= Settings.SwitchDuration - UE_SMALL_NUMBER)
	{
		// 精确落在本帧的真实目标上，避免曲线末端误差带入三维死区。
		VirtualTarget.Location = Center + Direction;
		SwitchArc.Reset();
		return;
	}

	const float Time = float(Arc.Elapsed / Settings.SwitchDuration);
	const FRichCurve* Curve = Settings.SwitchCurve.GetRichCurveConst();
	const float Progress = Curve && Curve->GetNumKeys() > 0
		? Curve->Eval(Time) : FMath::SmoothStep(0.f, 1.f, Time);
	const double Alpha = Time <= 0.f ? 0. : FMath::Clamp(Progress, 0.f, 1.f);

	// 首帧从起点沿短弧寻敌，后续仅累加终点方位的逐帧变化。半径和相对高度同步过渡。
	Arc.EndYaw += FMath::FindDeltaAngleDegrees(Arc.EndYaw, Direction.Rotation().Yaw);
	const double Yaw = FMath::Lerp(Arc.StartYaw, Arc.EndYaw, Alpha);
	const double Radius = FMath::Lerp(Arc.StartRadius, Direction.Size2D(), Alpha);
	const double Height = FMath::Lerp(Arc.StartHeight, Direction.Z, Alpha);
	VirtualTarget.Location = Center + FRotator(0., Yaw, 0.).Vector() * Radius + FVector(0., 0., Height);
}

void UFocusCameraModify::UpdateLockedPose(const AActor& Target, const FFocusCameraConfig& Settings,
	const FVector& Pivot, const FVector& PlayerLocation, double SocketZ, const FVector2D& TanHalfFov, float Dt)
{
	const auto& Config = Settings.Framing;
	const auto& Follow = Settings.Follow;
	const FVector Actual = Target.GetActorLocation();
	const FVector Direction = Actual - PlayerLocation;
	const double Hold = FMath::Max(0.f, Settings.MinDistance);
	const bool bNewTarget = FramedTarget.Get() != &Target;
	const double Threshold = bHolding && !bNewTarget ? FMath::Max(Hold, double(Config.ResumeDistance)) : Hold;
	bHolding = Direction.SizeSquared2D() <= FMath::Square(Threshold);

	if (bNewTarget)
	{
		// 只有从自由视角或解锁途中进入才创建过渡。换敌人由原有极坐标逻辑接管。
		Entering.Reset();
		if (FramedTarget.IsExplicitlyNull() && !bHolding)
		{
			Entering = FViewTransition{VisualRotation, LocalOffset, PivotLag, VisualRotation.Yaw};
		}
		// 连切从当前虚拟位置接续。旧目标被销毁时仍可从最后一帧的位置过渡。
		const FVector From = VirtualTarget.Location - PlayerLocation;
		SwitchArc.Reset();
		if (!FramedTarget.IsExplicitlyNull() && !bHolding && Settings.SwitchDuration > 0.f
			&& From.SizeSquared2D() > UE_SMALL_NUMBER)
		{
			const double Yaw = From.Rotation().Yaw;
			SwitchArc = FSwitchArc{Yaw, From.Size2D(), From.Z, Yaw};
			VirtualTarget = {};
		}
	}
	if (bHolding) Entering.Reset();
	if (bHolding || Settings.SwitchDuration <= 0.f) SwitchArc.Reset();
	if (bHolding || (bNewTarget && !SwitchArc))
	{
		YawVelocity = PitchVelocity = 0.;
		OffsetVelocity = FVector::ZeroVector;
	}
	if (bNewTarget || bHolding || ChangedComposition(Config, LastFraming))
	{
		// 先建立新构图。连续移动中也要能结束对准，避免一直追到中心。
		AcquireTime = 1.f;
	}
	FramedTarget = &Target;
	LastFraming = Config;

	// 虚拟支点仅跟随主角超出圆柱范围的部分。碰撞检测仍从真实弹簧臂起点出发。
	if (Follow.bUseDeadZone || Follow.bUseSpring)
	{
		const FVector Previous = LastPivot + PivotLag;
		const FVector Delta = Pivot - Previous;
		const double Radius = Follow.bUseDeadZone ? FMath::Max(0.f, Follow.PlayerRadius) : 0.;
		const double Height = Follow.bUseDeadZone ? FMath::Max(0.f, Follow.PlayerHalfHeight) : 0.;
		const FVector Excess = Delta - Delta.GetClampedToMaxSize2D(Radius);
		FVector Next = Previous;
		if (Delta.SizeSquared2D() <= Radius * Radius)
		{
			PivotVelocity.X = PivotVelocity.Y = 0.;
		}
		else
		{
			Next.X += FollowStep(Excess.X, PivotVelocity.X, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
			Next.Y += FollowStep(Excess.Y, PivotVelocity.Y, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
		}
		if (FMath::Abs(Delta.Z) <= Height) PivotVelocity.Z = 0.;
		else Next.Z += FollowStep(Delta.Z - FMath::Sign(Delta.Z) * Height, PivotVelocity.Z,
			Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
		PivotLag = Next - Pivot;
	}
	else
	{
		PivotLag = PivotVelocity = FVector::ZeroVector;
	}
	// 先更新两个世界空间参考点，再统一求解姿态。碰撞收臂不改变目标死区大小。
	const FVector Anchor = Pivot + PivotLag;
	const FVector Eye = Anchor + VisualRotation.RotateVector(LocalOffset);
	const double Depth = VisualRotation.UnrotateVector(Actual + FVector(0., 0., Config.TargetHeight) - Eye).X;
	bFilteringTarget = !SwitchArc && Follow.bUseDeadZone && !bHolding && AcquireTime <= 0.f && Depth > 1.;
	if (SwitchArc)
	{
		UpdateSwitchArc(PlayerLocation, Direction, Settings, Dt);
	}
	else if (bFilteringTarget)
	{
		VirtualTarget.Update(Actual, TanHalfFov * (2. * Depth), (Direction - PivotLag).Size2D(), Follow, Dt);
	}
	else
	{
		// 首次锁定、穿身和重新对准期间直接同步真实位置。
		VirtualTarget = {};
		VirtualTarget.Location = Actual;
	}
	if (bHolding) return;

	const FVector ToTarget = VirtualTarget.Location - (PlayerLocation + PivotLag);
	const FFramingPose Pose = SolveFraming(Config, ToTarget, PlayerLocation.Z - Pivot.Z, SocketZ, TanHalfFov);
	if (Entering)
	{
		// 从固定起点插值到实时构图，避免逐帧重复混合或再叠一层弹簧。
		auto& Entry = Entering.GetValue();
		const double Alpha = Entry.Advance(Dt, Settings.LockDuration, Settings.LockCurve);
		Entry.EndYaw += FMath::FindDeltaAngleDegrees(Entry.EndYaw, Pose.Rotation.Yaw);
		const double DesiredYaw = FMath::Lerp(Entry.Rotation.Yaw, Entry.EndYaw, Alpha);
		double Step = FMath::FindDeltaAngleDegrees(VisualRotation.Yaw, DesiredYaw);
		if (Config.MaxYawRate > 0.f && Settings.LockDuration > 0.f)
		{
			const double Limit = Config.MaxYawRate * FMath::Max(0.f, Dt);
			Step = FMath::Clamp(Step, -Limit, Limit);
		}
		VisualRotation.Yaw = FRotator::NormalizeAxis(VisualRotation.Yaw + Step);
		VisualRotation.Pitch = FMath::Lerp(Entry.Rotation.Pitch, Pose.Rotation.Pitch, Alpha);
		LocalOffset = FMath::Lerp(Entry.Offset, Pose.Offset, Alpha);
		if (Entry.Elapsed >= Settings.LockDuration - UE_SMALL_NUMBER)
		{
			Entering.Reset();
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(VisualRotation.Yaw, Pose.Rotation.Yaw)) < 0.01)
			{
				AcquireTime = 0.f;
			}
		}
		return;
	}
	const double YawError = FMath::FindDeltaAngleDegrees(VisualRotation.Yaw, Pose.Rotation.Yaw);
	double YawStep = FollowStep(YawError, YawVelocity, Follow, Follow.YawHz, Settings.YawSpeed, Dt);
	if (Config.MaxYawRate > 0.f)
	{
		const double Limit = Config.MaxYawRate;
		YawStep = FMath::Clamp(YawStep, -Limit * Dt, Limit * Dt);
		YawVelocity = FMath::Clamp(YawVelocity, -Limit, Limit);
	}
	VisualRotation.Yaw = FRotator::NormalizeAxis(VisualRotation.Yaw + YawStep);
	const double PitchError = Pose.Rotation.Pitch - VisualRotation.Pitch;
	const double PitchStep = FollowStep(PitchError, PitchVelocity, Follow, Follow.PitchHz, Settings.PitchSpeed, Dt);
	// 欠阻尼可回弹，但不能越过俯仰限制。从范围外的自由视角进入时仍允许平滑过渡。
	const double Pitch = VisualRotation.Pitch + PitchStep;
	VisualRotation.Pitch = FMath::Clamp(Pitch,
		FMath::Min(VisualRotation.Pitch, -double(FMath::Clamp(Config.MaxDownAngle, 0.f, 80.f))),
		FMath::Max(VisualRotation.Pitch, double(FMath::Clamp(Config.MaxUpAngle, 0.f, 80.f))));
	if (VisualRotation.Pitch != Pitch) PitchVelocity = 0.;
	const FVector Error = Pose.Offset - LocalOffset;
	LocalOffset.X += FollowStep(Error.X, OffsetVelocity.X, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
	LocalOffset.Y += FollowStep(Error.Y, OffsetVelocity.Y, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
	LocalOffset.Z += FollowStep(Error.Z, OffsetVelocity.Z, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
	// 弧线结束后再计算对准时间，长过渡不会被死区提前接管。
	if (SwitchArc) return;
	AcquireTime = FMath::Max(0.f, AcquireTime - Dt);
	if (FMath::Abs(YawError) < 0.01 && FMath::Abs(PitchError) < 0.01 && Error.IsNearlyZero(0.01))
	{
		AcquireTime = 0.f;
	}
}

void UFocusCameraModify::UpdateFraming(const AWcPlayerCharacter& Player, float DeltaTime, FMinimalViewInfo& View)
{
	const auto* Focus = Player.FocusComponent.Get();
	if (!IsValid(Focus) || !Focus->FocusCameraConfig.bEnabled || !Focus->FocusCameraConfig.Framing.bEnabled
		|| View.ProjectionMode != ECameraProjectionMode::Perspective)
	{
		ResetFraming();
		return;
	}

	const AActor* Target = Focus->GetFocusTarget();
	const bool bLocked = IsValid(Target) && !Target->IsActorBeingDestroyed();
	if (FramedPlayer.Get() != &Player)
	{
		ResetFraming();
		if (!bLocked) return;
	}

	const auto* Camera = Player.FindComponentByClass<UCameraComponent>();
	const auto* Arm = IsValid(Camera) && Camera->IsActive() ? Cast<USpringArmComponent>(Camera->GetAttachParent()) : nullptr;
	if (!IsValid(Arm) || !Arm->IsRegistered())
	{
		ResetFraming();
		return;
	}

	const FFocusCameraConfig& Settings = Focus->FocusCameraConfig;
	const FFocusFramingConfig& Config = Settings.Framing;
	const FVector Pivot = Arm->GetComponentLocation() + Arm->TargetOffset;
	const FRotator BaseRotation = View.Rotation;
	const FVector BaseOffset = BaseRotation.UnrotateVector(Arm->GetUnfixedCameraPosition() - Pivot);
	const double Blend = FollowAlpha(Config.BlendSpeed, DeltaTime);
	if (!FramedPlayer.IsValid())
	{
		FramedPlayer = &Player;
		LastPivot = Pivot;
		VisualRotation = BaseRotation;
		LocalOffset = BaseOffset;
	}

	if (bLocked)
	{
		Leaving.Reset();
		UpdateLockedPose(*Target, Settings, Pivot, Player.GetActorLocation(), Arm->SocketOffset.Z,
			GetFramingTangents(Player, View), DeltaTime);
	}
	else
	{
		// 只在解锁首帧采样差值。每帧叠加到实时基础视角，玩家可立即转动镜头。
		if (!Leaving)
		{
			Leaving = FViewTransition{(VisualRotation - PreviousBaseRotation).GetNormalized(),
				LocalOffset - PreviousBaseOffset, PivotLag, 0.};
		}
		Entering.Reset();
		bHolding = false;
		FramedTarget.Reset();
		SwitchArc.Reset();
		bFilteringTarget = false;
		PivotVelocity = FVector::ZeroVector;
		const double Remaining = 1. - Leaving->Advance(DeltaTime, Settings.UnlockDuration, Settings.UnlockCurve);
		if (Leaving->Elapsed >= Settings.UnlockDuration - UE_SMALL_NUMBER)
		{
			ResetFraming();
			return;
		}
		PivotLag = Leaving->Lag * Remaining;
		VisualRotation = BaseRotation + Leaving->Rotation * Remaining;
		LocalOffset = BaseOffset + Leaving->Offset * Remaining;
	}
	LastPivot = Pivot;
	PreviousBaseRotation = BaseRotation;
	PreviousBaseOffset = BaseOffset;
	VisualRotation.Roll = BaseRotation.Roll;
	View.Rotation = VisualRotation;
	View.Location = Pivot + PivotLag + VisualRotation.RotateVector(LocalOffset);

	// 臂的原始检测只覆盖蓝图机位。对绕转后的实际机位重新检测，绝不写回蓝图组件。
	double Available = 1.;
	if (Arm->bDoCollisionTest)
	{
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(FocusCamera), false, &Player);
		const float Radius = Config.ProbeRadius > 0.f ? Config.ProbeRadius : Arm->ProbeSize;
		if (Player.GetWorld()->SweepSingleByChannel(Hit, Pivot, View.Location, FQuat::Identity, Arm->ProbeChannel,
			FCollisionShape::MakeSphere(Radius), Query))
		{
			Available = Hit.Time;
		}
	}
	// 遇障碍立即收臂，转出墙角时渐进恢复。每帧仍以完整臂长探测，避免越过新障碍。
	CollisionFraction = FMath::Min(Available, FMath::Lerp(CollisionFraction, 1., Blend));
	View.Location = FMath::Lerp(Pivot, View.Location, CollisionFraction);
}
