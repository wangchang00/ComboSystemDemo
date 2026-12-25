#pragma once

#include "CoreMinimal.h"
#include "GameAnimationSample/TimeDilation/WcTimeDilationTypes.h"
#include "HitTimeDilation.generated.h"

class UWcTimeDilationSubsystem;

UENUM(BlueprintType, meta=(DisplayName="命中时缓对象"))
enum class EHitTimeDilationTarget : uint8
{
	Both UMETA(DisplayName="攻击者和受击者"),
	Attacker UMETA(DisplayName="攻击者"),
	Victim UMETA(DisplayName="受击者"),
	World UMETA(DisplayName="全局")
};

/** 命中时自动触发并按时结束。双方需要不同倍率时，分别添加两条配置。 */
USTRUCT(BlueprintType, meta=(DisplayName="命中时缓配置"))
struct GAMEANIMATIONSAMPLE_API FHitTimeDilationEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="作用对象"))
	EHitTimeDilationTarget Target = EHitTimeDilationTarget::Both;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="时间倍率", ClampMin="0.01", ClampMax="1"))
	float TimeScale = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="优先级"))
	int32 Priority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="渐入时间", ClampMin="0", Units="s"))
	float BlendInTime = 0.f;

	/** 不受时缓倍率影响，暂停时停止计时，不包含渐入和渐出。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="保持时间（真实秒）", ClampMin="0", Units="s"))
	float Duration = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="渐出时间", ClampMin="0", Units="s"))
	float BlendOutTime = 0.f;

	/** 刷新时，同一攻击者一次命中多个目标只会刷新自身一次时缓效果。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="时缓", meta=(DisplayName="叠加策略"))
	EWcTimeDilationStackPolicy StackPolicy = EWcTimeDilationStackPolicy::Refresh;

	void Apply(UWcTimeDilationSubsystem& System, AActor* Attacker, AActor* Victim) const;
};
