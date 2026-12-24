#pragma once

#include "CoreMinimal.h"
#include "FocusTypes.generated.h"

UENUM(BlueprintType)
enum class EFocusSwitchDirection : uint8
{
	Left, Right
};

UENUM(BlueprintType)
enum class EFocusLostReason : uint8
{
	Manual, TargetDead, TargetDestroyed, OutOfRange, LostSight, TargetInvalid, OwnerDead
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusConfig
{
	GENERATED_BODY()

	/** 自动搜索半径（厘米）。已锁定的目标离开该范围后仍可保持锁定。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="搜索半径", ClampMin="0", Units="cm"))
	float SearchRadius = 1500.f;

	/** 维持锁定的最远距离（厘米），同时限制直接指定目标和自动搜索。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大锁定距离", ClampMin="0", Units="cm"))
	float MaxFocusDistance = 2000.f;

	/** 以视线为中心的搜索半角（度）。直接指定目标时忽略此角度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="搜索半角", ClampMin="0", Units="deg", ClampMax="89"))
	float SearchHalfAngle = 60.f;

	/** 距离评分权重，越大越偏向近处目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="距离权重", ClampMin="0"))
	float DistanceWeight = 0.3f;

	/** 视角评分权重，越大越偏向视野中心的目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="角度权重", ClampMin="0"))
	float AngleWeight = 0.7f;

	/** 连续遮挡的容忍时长（秒）。恢复可见后重新计时。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="丢失视野容忍时长", ClampMin="0", Units="s"))
	float LostSightDuration = 1.5f;

	/** 锁定后定时检查目标的间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="检测间隔", ClampMin="0.01", Units="s"))
	float CheckInterval = 0.1f;

	/** 从当前锁定点沿输入方向搜索，半角越小，方向要求越严格。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="切换方向半角", ClampMin="1", ClampMax="90", Units="deg"))
	float SwitchHalfAngle = 55.f;

	/** 任意方向切换成功后的冷却时长（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="切换目标冷却时间", ClampMin="0", Units="s"))
	float SwitchCooldown = 0.25f;

	/** 目标死亡或销毁时尝试自动锁定其他可见目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="自动切换目标"))
	bool bAutoSwitchTarget = true;
};

/** 按目标胶囊体在屏幕上的高度缩放锁定标记。 */
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusMarkerScaleConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="启用自适应缩放"))
	bool bEnabled = true;

	/** 目标达到此高度时标记为原始大小，单位为扣除 DPI 缩放后的 UMG 逻辑单位。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="参考人物屏幕高度", ClampMin="1", EditCondition="bEnabled"))
	float ReferenceHeight = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最小缩放比例", ClampMin="0.01", EditCondition="bEnabled"))
	float MinScale = 0.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大缩放比例", ClampMin="0.01", EditCondition="bEnabled"))
	float MaxScale = 1.2f;

	/** 数值越大跟随越快，设为 0 时立即应用目标比例。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="缩放插值速度", ClampMin="0", EditCondition="bEnabled"))
	float InterpSpeed = 10.f;
};

/** DT_Monster 中每种怪物的锁定点配置。 */
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusTargetConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Focus", meta=(DisplayName="可被锁定"))
	bool bCanBeFocused = true;

	/** 本角色被锁定时使用的骨骼或挂点，优先从显示网格读取。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Focus", meta=(DisplayName="锁定骨骼或挂点", EditCondition="bCanBeFocused"))
	FName FocusSocketName = TEXT("spine_03");

	/** 找不到挂点时，相对于角色原点的局部偏移（厘米），忽略角色缩放。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Focus", meta=(DisplayName="备用锁定点偏移", EditCondition="bCanBeFocused"))
	FVector FallbackOffset = FVector::ZeroVector;
};
