#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BackForceComponent.generated.h"

UENUM(BlueprintType)
enum class EBackForceTransition : uint8
{
	Linear UMETA(DisplayName="匀速"),
	EaseIn UMETA(DisplayName="加速"),
	EaseOut UMETA(DisplayName="减速"),
	EaseInOut UMETA(DisplayName="先加速后减速"),
	Spring UMETA(DisplayName="阻尼弹簧")
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FBackForceSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BackForce", meta=(ClampMin="0", Units="cm"))
	float Distance = 200.f;

	/** Zero applies the full displacement immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BackForce", meta=(ClampMin="0", Units="s"))
	float Duration = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BackForce")
	EBackForceTransition Transition = EBackForceTransition::EaseOut;

	/** 1 is critically damped. Lower values allow travel beyond Distance before settling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BackForce", meta=(ClampMin="0.4", ClampMax="1.0", EditCondition="Transition == EBackForceTransition::Spring", EditConditionHides))
	float SpringDampingRatio = 1.f;
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FBackForceConfig : public FBackForceSettings
{
	GENERATED_BODY()

	FBackForceConfig() = default;
	FBackForceConfig(const FBackForceSettings& Settings, const FVector& InDirection)
		: FBackForceSettings(Settings), Direction(InDirection) {}

	/** World-space direction. Magnitude is ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="BackForce")
	FVector Direction = FVector::ForwardVector;
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UBackForceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBackForceComponent();

	/** Adds an independent knockback task to the owner. */
	UFUNCTION(BlueprintCallable, Category="Hit|BackForce")
	bool StartBackForce(const FBackForceConfig& Config);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	int32 GetActiveTaskCount() const { return ActiveTasks.Num(); }

	struct FBackForceTask
	{
		FVector Displacement;
		float Duration;
		EBackForceTransition Transition;
		float SpringDampingRatio;
		float Elapsed = 0.f;
		float Progress = 0.f;
		float Step = 0.f;

		FVector Advance(float DeltaTime);

	private:
		float Evaluate(float T) const;
		float EvaluateSpring(float T) const;
	};

#if WITH_EDITOR
	// 只读调试视图，瞬时任务也会保留最后一次启动参数。
	TConstArrayView<FBackForceTask> GetDebugTasks() const { return ActiveTasks; }
	const TOptional<FBackForceConfig>& GetDebugLastForce() const { return DebugLastForce; }
#endif

private:
	static bool CanApplyBackForce(AActor* Target);

	TArray<FBackForceTask> ActiveTasks;
#if WITH_EDITOR
	TOptional<FBackForceConfig> DebugLastForce;
#endif
};
