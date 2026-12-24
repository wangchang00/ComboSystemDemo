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

	struct FAxisFollow
	{
		double Fraction = 1.; // 本轴只修正越过死区边缘的部分。
		double Speed = 1.;
	};

	FAxisFollow ScreenFollow(double Error, double Dead, double Soft)
	{
		const double Distance = FMath::Abs(Error);
		if (Distance <= Dead) return {0., 0.};
		const double Strength = Soft > Dead ? FMath::SmoothStep(Dead, Soft, Distance) : 1.;
		return {1. - Dead / Distance, FMath::Lerp(0.4, 1., Strength)};
	}

	// 输入相对误差，返回这一帧的位移。旋转先取最短角差，避免在 ±180° 处绕远。
	double FollowStep(double Error, double& Velocity, const FFocusFollowConfig& Follow, float Hz,
		float ExpSpeed, float Dt, FAxisFollow Axis = {})
	{
		if (Axis.Fraction <= 0. || (FMath::Abs(Error) < 1.e-6 && FMath::Abs(Velocity) < 1.e-4))
		{
			Velocity = 0.;
			return 0.;
		}
		const double Goal = Error * Axis.Fraction;
		if (!Follow.bUseSpring)
		{
			Velocity = 0.;
			return Goal * FollowAlpha(ExpSpeed, Dt * Axis.Speed);
		}
		const float Frequency = FMath::Clamp(Hz, 0.1f, 20.f) * Axis.Speed;
		const float Damping = FMath::Clamp(Follow.DampingRatio, 0.1f, 3.f);
		// 引擎弹簧使用指数近似，低帧率和高频率下细分步长，避免大步长导致失稳。
		const float Time = FMath::Clamp(Dt, 0.f, 0.25f);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Time * UE_TWO_PI * Frequency));
		double Step = 0.;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			FMath::SpringDamper(Step, Velocity, Goal, 0., Time / Steps, Frequency, Damping);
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
	FramedPlayer.Reset();
	FramedTarget.Reset();
	PivotLag = PivotVelocity = OffsetVelocity = FVector::ZeroVector;
	YawVelocity = PitchVelocity = AcquireTime = 0.f;
	bHolding = false;
	CollisionFraction = 1.;
}

void UFocusCameraModify::UpdateLockedPose(const AActor& Target, const FFocusCameraConfig& Settings,
	const FVector& Pivot, const FVector& PlayerLocation, double SocketZ, const FVector2D& TanHalfFov, float Dt)
{
	const auto& Config = Settings.Framing;
	const auto& Follow = Settings.Follow;
	const FVector Direction = Target.GetActorLocation() - PlayerLocation;
	const double Hold = FMath::Max(0.f, Settings.MinDistance);
	const double Threshold = bHolding ? FMath::Max(Hold, double(Config.ResumeDistance)) : Hold;
	bHolding = Direction.SizeSquared2D() <= FMath::Square(Threshold);

	const bool bNewTarget = FramedTarget.Get() != &Target;
	if (bNewTarget || bHolding)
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
	if (bHolding) return;

	const FVector Anchor = Pivot + PivotLag;
	const FFramingPose Pose = SolveFraming(Config, Direction - PivotLag, PlayerLocation.Z - Pivot.Z, SocketZ, TanHalfFov);
	FAxisFollow Horizontal, Vertical;
	if (Follow.bUseDeadZone && AcquireTime <= 0.f)
	{
		// 用本帧的目标点和移动后的机位判定，包含上帧碰撞压缩。目标在身后时允许全速转回。
		const FVector Eye = FMath::Lerp(Pivot, Anchor + VisualRotation.RotateVector(LocalOffset), CollisionFraction);
		const FVector Point = Target.GetActorLocation() + FVector(0, 0, Config.TargetHeight);
		const FVector Local = VisualRotation.UnrotateVector(Point - Eye);
		if (Local.X > 1. && FVector::DotProduct(Direction, FRotator(0, VisualRotation.Yaw, 0).Vector()) > 0.)
		{
			const FFocusFramingGuides Guides(Config);
			const FVector2D Dead = Follow.DeadExtent(), Soft = Follow.SoftExtent();
			const double X = 0.5 + Local.Y / (2. * Local.X * TanHalfFov.X);
			const double Y = 0.5 - Local.Z / (2. * Local.X * TanHalfFov.Y);
			Horizontal = ScreenFollow(X - Guides.TargetX(), Dead.X, Soft.X);
			Vertical = ScreenFollow(Y - Guides.TargetY, Dead.Y, Soft.Y);
		}
	}
	const double YawError = FMath::FindDeltaAngleDegrees(VisualRotation.Yaw, Pose.Rotation.Yaw);
	double YawStep = FollowStep(YawError, YawVelocity, Follow, Follow.YawHz, Settings.YawSpeed, Dt, Horizontal);
	if (Config.MaxYawRate > 0.f)
	{
		const double Limit = Config.MaxYawRate;
		YawStep = FMath::Clamp(YawStep, -Limit * Dt, Limit * Dt);
		YawVelocity = FMath::Clamp(YawVelocity, -Limit, Limit);
	}
	VisualRotation.Yaw = FRotator::NormalizeAxis(VisualRotation.Yaw + YawStep);
	const double PitchError = Pose.Rotation.Pitch - VisualRotation.Pitch;
	const double PitchStep = FollowStep(PitchError, PitchVelocity, Follow, Follow.PitchHz, Settings.PitchSpeed, Dt, Vertical);
	// 欠阻尼可回弹，但不能越过俯仰限制。从范围外的自由视角进入时仍允许平滑过渡。
	const double Pitch = VisualRotation.Pitch + PitchStep;
	VisualRotation.Pitch = FMath::Clamp(Pitch,
		FMath::Min(VisualRotation.Pitch, -double(FMath::Clamp(Config.MaxDownAngle, 0.f, 80.f))),
		FMath::Max(VisualRotation.Pitch, double(FMath::Clamp(Config.MaxUpAngle, 0.f, 80.f))));
	if (VisualRotation.Pitch != Pitch) PitchVelocity = 0.;
	const FVector Error = Pose.Offset - LocalOffset;
	LocalOffset.X += FollowStep(Error.X, OffsetVelocity.X, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
	LocalOffset.Y += FollowStep(Error.Y, OffsetVelocity.Y, Follow, Follow.PositionHz, Config.BlendSpeed, Dt, Horizontal);
	LocalOffset.Z += FollowStep(Error.Z, OffsetVelocity.Z, Follow, Follow.PositionHz, Config.BlendSpeed, Dt);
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
		UpdateLockedPose(*Target, Settings, Pivot, Player.GetActorLocation(), Arm->SocketOffset.Z,
			GetFramingTangents(Player, View), DeltaTime);
	}
	else
	{
		// 解锁立即放行输入，同时消除相对基础镜头的差值和支点滞后。
		bHolding = false;
		FramedTarget.Reset();
		PivotVelocity = FVector::ZeroVector;
		PivotLag *= 1. - Blend;
		const FRotator Correction = (VisualRotation - PreviousBaseRotation).GetNormalized() * (1. - Blend);
		const FVector Translation = (LocalOffset - PreviousBaseOffset) * (1. - Blend);
		if (Correction.IsNearlyZero(0.05) && Translation.IsNearlyZero(0.1) && PivotLag.IsNearlyZero(0.1))
		{
			ResetFraming();
			return;
		}
		VisualRotation = BaseRotation + Correction;
		LocalOffset = BaseOffset + Translation;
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
