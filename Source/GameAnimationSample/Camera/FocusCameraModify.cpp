#include "FocusCameraModify.h"

#include "FocusComponent.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"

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
