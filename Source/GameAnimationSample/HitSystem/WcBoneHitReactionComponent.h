#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionCaculate.h"
#include "WcBoneHitReactionComponent.generated.h"

class UDamageHitProcessComponent;
class UWcBoneHitReactionConfig;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UWcBoneHitReactionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWcBoneHitReactionComponent();

	/** 留空使用 UEFN Mannequin 默认配置。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Bone Hit Reaction")
	TObjectPtr<UWcBoneHitReactionConfig> Config;

	/** 默认跟随角色的 CustomTimeDilation。勾选后只跟随世界时缓和暂停。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Bone Hit Reaction", meta=(DisplayName="使用世界时间"))
	bool bUseWorldTime = false;

	UFUNCTION(BlueprintCallable, Category="Bone Hit Reaction")
	void ResetReactions();

	/** 仅在动画 PreUpdate 的游戏线程中调用。 */
	void GetPoseSnapshot(FWcBoneHitRotations& OutRotations);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	UFUNCTION()
	void HandleHit(const FDamageHitContext& Context);

	const UWcBoneHitReactionConfig& GetConfig() const;
	double UpdateReactionTime();
	double LastWorldTime = -1.0;
	double ReactionTime = 0.0;

	TWeakObjectPtr<UDamageHitProcessComponent> HitProcessor;
	FWcBoneHitReactionCaculate Caculate;
};
