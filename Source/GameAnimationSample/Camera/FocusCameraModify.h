#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "FocusCameraModify.generated.h"

/** 屏幕比例使用 0~1。以下设置只影响锁定画面，不修改控制器或移动方向。 */
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusFramingConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="动态左右构图"))
	bool bEnabled = true;

	/** 默认主角在左。镜像会同时翻转中点和间隔。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="主角在右"))
	bool bMirror = false;

	/** 两人投影横坐标的平均值。运行时限制在能让两人分居中线两侧的范围。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="横向中点", ClampMin="0.25", ClampMax="0.75"))
	float CenterX = 0.49f;

	/** 0.14 表示占画宽的 14%。近距离达到绕转上限时允许缩小。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="横向间隔", ClampMin="0.01", ClampMax="0.5"))
	float Separation = 0.14f;

	/** 从画面顶部向下量取。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="目标纵向位置", ClampMin="0.1", ClampMax="0.9"))
	float TargetY = 0.36f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="目标原点高度修正", Units="cm"))
	float TargetHeight = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="构图臂长", ClampMin="100", Units="cm"))
	float ArmLength = 330.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大绕转角", ClampMin="0", ClampMax="80", Units="deg"))
	float MaxOrbit = 48.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="构图最大俯角", ClampMin="0", ClampMax="80", Units="deg"))
	float MaxDownAngle = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="构图最大仰角", ClampMin="0", ClampMax="80", Units="deg"))
	float MaxUpAngle = 25.f;

	/** 仅限制画面转速，0 表示不限速。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="最大水平转速（度/秒）", ClampMin="0"))
	float MaxYawRate = 420.f;

	/** 进入穿身保护后，超过此水平距离才恢复跟随。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="穿身恢复距离", ClampMin="0", Units="cm"))
	float ResumeDistance = 80.f;

	/** 碰撞恢复、解锁过渡和关闭弹簧时的位置跟随。0 表示直接应用。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="构图过渡速度", ClampMin="0"))
	float BlendSpeed = 10.f;

	/** 沿用弹簧臂碰撞通道。0 使用弹簧臂自身的探测半径。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="构图碰撞半径", ClampMin="0", Units="cm"))
	float ProbeRadius = 12.f;
};

/** 屏幕范围均为相对目标基准点的单侧距离。软区外沿包含死区。 */
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusFollowConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="启用构图死区"))
	bool bUseDeadZone = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="水平死区半宽", ClampMin="0", ClampMax="0.5"))
	float DeadX = 0.04f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="垂直死区半高", ClampMin="0", ClampMax="0.5"))
	float DeadY = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="水平软区半宽", ClampMin="0", ClampMax="0.5"))
	float SoftX = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="垂直软区半高", ClampMin="0", ClampMax="0.5"))
	float SoftY = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="主角水平死区", ClampMin="0", Units="cm"))
	float PlayerRadius = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="主角垂直死区", ClampMin="0", Units="cm"))
	float PlayerHalfHeight = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="启用弹簧阻尼"))
	bool bUseSpring = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="水平弹簧频率", ClampMin="0.1", ClampMax="20", Units="Hz"))
	float YawHz = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="垂直弹簧频率", ClampMin="0.1", ClampMax="20", Units="Hz"))
	float PitchHz = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="位置弹簧频率", ClampMin="0.1", ClampMax="20", Units="Hz"))
	float PositionHz = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="弹簧阻尼比", ClampMin="0.1", ClampMax="3"))
	float DampingRatio = 1.f;

	FVector2D DeadExtent() const { return {FMath::Clamp(DeadX, 0.f, 0.5f), FMath::Clamp(DeadY, 0.f, 0.5f)}; }
	FVector2D SoftExtent() const
	{
		const FVector2D Dead = DeadExtent();
		return {FMath::Clamp(double(SoftX), Dead.X, 0.5), FMath::Clamp(double(SoftY), Dead.Y, 0.5)};
	}
};

/** 求解器和调试绘制共用的屏幕基准。间隔表示期望值，贴身或碰撞时实际投影可以偏离。 */
struct FFocusFramingGuides
{
	explicit FFocusFramingGuides(const FFocusFramingConfig& Config)
		: Gap(FMath::Clamp(Config.Separation, 0.01f, 0.5f))
		, CenterBias(FMath::Clamp(0.5 - Config.CenterX, -0.45 * Gap, 0.45 * Gap))
		, TargetY(FMath::Clamp(Config.TargetY, 0.1f, 0.9f))
		, Sign(Config.bMirror ? -1. : 1.)
	{}

	double CenterX() const { return 0.5 - Sign * CenterBias; }
	double PlayerX() const { return CenterX() - Sign * Gap * 0.5; }
	double TargetX() const { return CenterX() + Sign * Gap * 0.5; }

	const double Gap;
	const double CenterBias;
	const double TargetY;
	const double Sign;
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FFocusCameraConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="启用锁定相机"))
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="双人构图"))
	FFocusFramingConfig Framing;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="死区与弹簧跟随"))
	FFocusFollowConfig Follow;

	/** 基础控制器俯角。双人构图开启时，最终画面由目标纵向位置决定。 */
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

/** 每个本地相机独立保存构图过渡。控制旋转和最终镜头分开处理。 */
UCLASS()
class GAMEANIMATIONSAMPLE_API UFocusCameraModify : public UObject
{
	GENERATED_BODY()

public:
	void UpdateControlRotation(const class AWcPlayerCharacter& Player, float DeltaTime, FRotator& OutViewRotation,
		FRotator& OutDeltaRot) const;

	void UpdateFraming(const AWcPlayerCharacter& Player, float DeltaTime, struct FMinimalViewInfo& View);
	void ResetFraming();

private:
	void UpdateLockedPose(const AActor& Target, const FFocusCameraConfig& Settings, const FVector& Pivot,
		const FVector& PlayerLocation, double SocketZ, const FVector2D& TanHalfFov, float DeltaTime);

	TWeakObjectPtr<const AWcPlayerCharacter> FramedPlayer;
	TWeakObjectPtr<const AActor> FramedTarget;
	FFocusFramingConfig LastFraming;
	FVector LastPivot = FVector::ZeroVector;
	FVector PivotLag = FVector::ZeroVector;
	FVector PivotVelocity = FVector::ZeroVector;
	FVector OffsetVelocity = FVector::ZeroVector;
	double YawVelocity = 0.;
	double PitchVelocity = 0.;
	float AcquireTime = 0.f;
	FVector LocalOffset = FVector::ZeroVector;
	FRotator VisualRotation = FRotator::ZeroRotator;
	FRotator PreviousBaseRotation = FRotator::ZeroRotator;
	FVector PreviousBaseOffset = FVector::ZeroVector;
	double CollisionFraction = 1.;
	bool bHolding = false;
};
