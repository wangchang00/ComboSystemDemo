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
	// 由引擎统一叠加剩余输入并应用视角限制。
	Super::ProcessViewRotation(DeltaTime, OutViewRotation, OutDeltaRot);
}
