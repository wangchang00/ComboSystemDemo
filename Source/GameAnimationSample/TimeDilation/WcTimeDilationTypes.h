#pragma once

#include "CoreMinimal.h"
#include "WcTimeDilationTypes.generated.h"

UENUM(BlueprintType, meta=(DisplayName="时缓作用范围"))
enum class EWcTimeDilationScope : uint8
{
	World UMETA(DisplayName="全局"),
	Actor UMETA(DisplayName="指定对象")
};

UENUM(BlueprintType, meta=(DisplayName="时缓叠加策略"))
enum class EWcTimeDilationStackPolicy : uint8
{
	Refresh UMETA(DisplayName="刷新已有请求"),
	Independent UMETA(DisplayName="独立叠加")
};

USTRUCT(BlueprintType, meta=(DisplayName="时缓句柄"))
struct GAMEANIMATIONSAMPLE_API FWcTimeDilationHandle
{
	GENERATED_BODY()

	// Globally unique, resolved only against the issuing world's active requests.
	UPROPERTY(meta=(DisplayName="请求标识"))
	FGuid Id;
};

USTRUCT(BlueprintType, meta=(DisplayName="时缓请求"))
struct GAMEANIMATIONSAMPLE_API FWcTimeDilationRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="作用范围"))
	EWcTimeDilationScope Scope = EWcTimeDilationScope::World;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="时间倍率", ClampMin="0.01", ClampMax="1"))
	float TimeScale = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="优先级"))
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="渐入时间", ClampMin="0", Units="s"))
	float BlendInTime = 0.f;

	/** 按真实秒数计时，不受时缓倍率影响，游戏暂停时停止计时。不包含渐入和渐出时间。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="保持时间（真实秒）", ClampMin="0", Units="s", EditCondition="!bUntilReleased"))
	float Duration = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="渐出时间", ClampMin="0", Units="s"))
	float BlendOutTime = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="持续至手动释放"))
	bool bUntilReleased = false;

	/** 刷新时复用同一来源、作用范围和目标的请求句柄。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="时缓", meta=(DisplayName="叠加策略"))
	EWcTimeDilationStackPolicy StackPolicy = EWcTimeDilationStackPolicy::Refresh;
};
