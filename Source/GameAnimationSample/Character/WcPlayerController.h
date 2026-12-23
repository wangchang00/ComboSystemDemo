#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "WcPlayerController.generated.h"

/** 项目玩家控制器，统一指定战斗相机管理器。 */
UCLASS()
class GAMEANIMATIONSAMPLE_API AWcPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AWcPlayerController();
};
