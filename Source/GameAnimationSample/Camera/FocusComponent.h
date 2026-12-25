#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FocusCameraModify.h"
#include "FocusTypes.h"
#include "FocusComponent.generated.h"

class AWcCharacter;
class UUserWidget;
class UWidgetComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnFocusStarted, AActor*, Target);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFocusEnded, AActor*, Target, EFocusLostReason, Reason);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnFocusTargetChanged, AActor*, Previous, AActor*, Current);

UCLASS(Blueprintable, ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UFocusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UFocusComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="锁定配置"))
	FFocusConfig FocusConfig;

	/** 短时间内累计的鼠标二维位移长度，数值越大越不容易误切换。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus|Input", meta=(DisplayName="鼠标切换阈值", ClampMin="1"))
	float MouseSwitchThreshold = 30.f;

	/** 对应 IA_Look_Gamepad 经输入映射修饰后的二维向量长度。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus|Input", meta=(DisplayName="右摇杆切换阈值", ClampMin="0.01"))
	float StickSwitchThreshold = 35.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Focus", meta=(DisplayName="锁定相机配置"))
	FFocusCameraConfig FocusCameraConfig;

	/** 本地玩家的屏幕锁定标记。留空时仅保留目标管理。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Focus|UI", meta=(DisplayName="锁定标记控件类"))
	TSubclassOf<UUserWidget> FocusMarkerClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Focus|UI", meta=(DisplayName="锁定标记缩放"))
	FFocusMarkerScaleConfig MarkerScaleConfig;

	/** 从未锁定进入锁定状态时触发。 */
	UPROPERTY(BlueprintAssignable, Category="Focus")
	FOnFocusStarted OnFocusStarted;

	/** 解除锁定时触发。若原目标已销毁，Target 可能为空。 */
	UPROPERTY(BlueprintAssignable, Category="Focus")
	FOnFocusEnded OnFocusEnded;

	/** 直接换目标只触发此事件，不重复触发结束和开始。原目标已销毁时 Previous 可能为空。 */
	UPROPERTY(BlueprintAssignable, Category="Focus")
	FOnFocusTargetChanged OnFocusTargetChanged;

	/** 已锁定时解除，否则自动搜索。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	void ToggleFocus();

	/** 选择视野内评分最高的可见目标，已锁定时保留当前目标。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	bool StartFocus();

	/** 直接指定目标，忽略视角和搜索半径，仍检查可见性与最大距离。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	bool SetFocusTarget(AActor* Target);

	/** 手动解除锁定，不会自动选择新目标。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	void StopFocus();

	/** 从当前锁定点沿屏幕方向切换。X 向右，Y 向下，输入长度不影响评分。 */
	UFUNCTION(BlueprintCallable, Category="Focus|Input", meta=(DisplayName="按屏幕方向切换锁定目标"))
	bool SwitchFocusByDirection(FVector2D ScreenDirection);

	/** 保留原有左右切换入口，与二维切换共用评分和冷却。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	bool SwitchFocusTarget(EFocusSwitchDirection Direction);

	/** 左切输入入口，未锁定或切换冷却中时返回 false。 */
	UFUNCTION(BlueprintCallable, Category="Focus|Input")
	bool SwitchFocusLeft() { return SwitchFocusTarget(EFocusSwitchDirection::Left); }

	/** 右切输入入口，与左切共用切换冷却。 */
	UFUNCTION(BlueprintCallable, Category="Focus|Input")
	bool SwitchFocusRight() { return SwitchFocusTarget(EFocusSwitchDirection::Right); }

	/** 返回当前锁定对象，未锁定或目标已销毁时返回空。 */
	UFUNCTION(BlueprintPure, Category="Focus")
	AActor* GetFocusTarget() const { return FocusTarget.Get(); }

	/** 当前是否持有有效的目标引用。 */
	UFUNCTION(BlueprintPure, Category="Focus")
	bool IsFocusing() const { return FocusTarget.IsValid(); }

	/** 获取主角进行视线检测的起点。 */
	UFUNCTION(BlueprintPure, Category="Focus")
	FVector GetOwnerFocusLocation() const;

	/** 获取当前目标的锁定点世界坐标，未锁定时返回零向量。 */
	UFUNCTION(BlueprintPure, Category="Focus")
	FVector GetFocusLocation() const;

	/** 检查是否可直接锁定目标，包含视线检测。 */
	UFUNCTION(BlueprintCallable, Category="Focus")
	bool CanFocusTarget(AActor* Target) const;

	/** 蓝图可重写此函数以过滤友方或特殊状态的目标。 */
	UFUNCTION(BlueprintNativeEvent, BlueprintPure, Category="Focus")
	bool IsTargetAllowed(AActor* Target) const;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FFocusAnchor;
	static bool IsFocusCharacterAlive(const AWcCharacter* Character);
	static const FFocusTargetConfig* GetTargetConfig(const AWcCharacter& Character);
	static FFocusAnchor ResolveAnchor(const AWcCharacter& Character);

	UPROPERTY(Transient)
	TObjectPtr<UWidgetComponent> FocusMarker;

	TWeakObjectPtr<AActor> FocusTarget;
	FTimerHandle CheckTimer;
	double LostSightSince = -1.;
	double NextSwitchTime = 0.;

	AWcCharacter* FindTarget(TOptional<FVector2D> SwitchDirection = {}) const;
	bool HasSight(const AWcCharacter& Target) const;
	TOptional<EFocusLostReason> GetInvalidReason(AWcCharacter* Target) const;
	void ChangeTarget(AWcCharacter& Target);
	void ShowMarker(AWcCharacter& Target);
	void UpdateMarkerScale(float DeltaTime, bool bImmediate);
	void HideMarker();
	void CheckFocus();
	void ClearFocus(EFocusLostReason Reason);
};
