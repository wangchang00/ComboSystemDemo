#include "WcPlayerController.h"

#include "GameAnimationSample/Camera/WcCameraManager.h"

AWcPlayerController::AWcPlayerController()
{
	PlayerCameraManagerClass = AWcCameraManager::StaticClass();
}
