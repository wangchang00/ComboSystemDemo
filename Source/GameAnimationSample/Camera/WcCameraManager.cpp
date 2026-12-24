#include "WcCameraManager.h"
#include "FocusCameraModify.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameFramework/PlayerController.h"

AWcCameraManager::AWcCameraManager()
{
	FocusCameraModify = CreateDefaultSubobject<UFocusCameraModify>(TEXT("FocusCameraModify"));
}

void AWcCameraManager::ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot)
{
	// 只更新当前控制的主角，过场镜头和其他观察对象沿用引擎逻辑。
	const auto* PC = GetOwningPlayerController();
	const auto* Player = Cast<AWcPlayerCharacter>(GetViewTarget());
	if (IsValid(PC) && IsValid(Player) && PC->GetPawn() == Player)
	{
		FocusCameraModify->UpdateControlRotation(*Player, DeltaTime, OutViewRotation, OutDeltaRot);
	}
	else
	{
		FocusCameraModify->ResetFraming();
	}
	// 由引擎统一叠加剩余输入并应用视角限制。
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}

void AWcCameraManager::UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime)
{
	// 先读蓝图本帧的基础机位，再做构图。震屏、后处理和视点混合仍由引擎执行。
	Super::UpdateViewTargetInternal(OutVT, DeltaTime);
	const auto* PC = GetOwningPlayerController();
	const auto* Player = Cast<AWcPlayerCharacter>(OutVT.Target);
	if (IsValid(PC) && IsValid(Player) && PC->GetPawn() == Player)
	{
		FocusCameraModify->UpdateFraming(*Player, DeltaTime, OutVT.POV);
	}
}
