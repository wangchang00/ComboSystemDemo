#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "FocusCameraModify.generated.h"

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusCameraConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="启用锁定相机"))
	bool bEnabled = true;

	/** 相同高度时的向下观察角度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="基础俯视角度", Units="deg", ClampMin="0", ClampMax="89"))
	float DownAngle = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大仰角", Units="deg", ClampMin="0", ClampMax="89"))
	float MaxUpAngle = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大俯角", Units="deg", ClampMin="0", ClampMax="89"))
	float MaxDownAngle = 45.f;

	/** 插值速度越大，跟随越快。设为零时立即对准。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="水平跟随速度", ClampMin="0"))
	float YawSpeed = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="垂直跟随速度", ClampMin="0"))
	float PitchSpeed = 6.f;

	/** 穿身时距离过近，保持当前视角，避免方向不稳定。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最小有效水平距离", Units="cm", ClampMin="0"))
	float MinDistance = 50.f;
};

/** 由相机管理器在控制器更新视角时调用，不持有角色或锁定目标。 */
UCLASS()
class GAMEANIMATIONSAMPLE_API UFocusCameraModify : public UObject
{
	GENERATED_BODY()

public:
	void UpdateControlRotation(const class AWcPlayerCharacter& Player, float DeltaTime, FRotator& OutViewRotation,
		FRotator& OutDeltaRot) const;
};
