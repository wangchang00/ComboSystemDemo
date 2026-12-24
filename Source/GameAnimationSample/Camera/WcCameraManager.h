#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "WcCameraManager.generated.h"

class UFocusCameraModify;

UCLASS(Blueprintable)
class GAMEANIMATIONSAMPLE_API AWcCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AWcCameraManager();

	virtual void ProcessViewRotation(float DeltaTime, FRotator& OutViewRotation, FRotator& OutDeltaRot) override;
	const UFocusCameraModify* GetFocusCameraModify() const { return FocusCameraModify.Get(); }

protected:
	virtual void UpdateViewTargetInternal(FTViewTarget& OutVT, float DeltaTime) override;

private:
	/** 每个相机管理器持有独立的锁定相机逻辑对象。 */
	UPROPERTY()
	TObjectPtr<class UFocusCameraModify> FocusCameraModify;
};
