#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharacterSFXComponent.generated.h"

class UAudioComponent;
class USoundBase;

/** 管理角色的本地音效。同一角色内相同的非空标识会替换旧音效，空标识允许叠加。 */
UCLASS(ClassGroup=(SFX), meta=(BlueprintSpawnableComponent, DisplayName="角色音效管理组件"))
class GAMEANIMATIONSAMPLE_API UCharacterSFXComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UCharacterSFXComponent();

	/** 跟随角色网格、骨骼或插槽播放。持续时间为零时自然结束，循环音效需主动停止。 */
	UFUNCTION(BlueprintCallable, Category="角色音效", meta=(DisplayName="播放附着音效", ReturnDisplayName="音效实例",
		AutoCreateRefTerm="RelativeTransform", AdvancedDisplay="RelativeTransform,Duration,VolumeMultiplier,PitchMultiplier"))
	UAudioComponent* PlayAttachedSound(UPARAM(DisplayName="音效") USoundBase* Sound,
		UPARAM(DisplayName="相对变换") const FTransform& RelativeTransform,
		UPARAM(DisplayName="音效标识") FName SoundId = NAME_None, UPARAM(DisplayName="插槽或骨骼") FName SocketName = NAME_None,
		UPARAM(DisplayName="持续时间（秒）") float Duration = 0.f, UPARAM(DisplayName="音量倍率") float VolumeMultiplier = 1.f,
		UPARAM(DisplayName="音高倍率") float PitchMultiplier = 1.f);

	/** 在固定世界位置播放，不跟随角色移动。持续时间为零时自然结束。 */
	UFUNCTION(BlueprintCallable, Category="角色音效", meta=(DisplayName="在指定位置播放音效", ReturnDisplayName="音效实例",
		AdvancedDisplay="Duration,VolumeMultiplier,PitchMultiplier"))
	UAudioComponent* PlaySoundAtLocation(UPARAM(DisplayName="音效") USoundBase* Sound,
		UPARAM(DisplayName="世界变换") const FTransform& WorldTransform, UPARAM(DisplayName="音效标识") FName SoundId = NAME_None,
		UPARAM(DisplayName="持续时间（秒）") float Duration = 0.f, UPARAM(DisplayName="音量倍率") float VolumeMultiplier = 1.f,
		UPARAM(DisplayName="音高倍率") float PitchMultiplier = 1.f);

	UFUNCTION(BlueprintPure, Category="角色音效", meta=(DisplayName="查找音效", ReturnDisplayName="音效实例"))
	UAudioComponent* FindSound(UPARAM(DisplayName="音效标识") FName SoundId) const;

	UFUNCTION(BlueprintCallable, Category="角色音效", meta=(DisplayName="停止音效", ReturnDisplayName="已停止"))
	bool StopSound(UPARAM(DisplayName="音效标识") FName SoundId);

	UFUNCTION(BlueprintCallable, Category="角色音效", meta=(DisplayName="停止音效实例", ReturnDisplayName="已停止"))
	bool StopSoundInstance(UPARAM(DisplayName="音效实例") UAudioComponent* Instance);

	UFUNCTION(BlueprintCallable, Category="角色音效", meta=(DisplayName="停止全部角色音效"))
	void StopAllSounds();

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FActiveSoundEntry
	{
		FName Id;
		TWeakObjectPtr<UAudioComponent> Instance;
	};

	TArray<FActiveSoundEntry> ActiveSounds;

	UAudioComponent* StartSound(USoundBase* Sound, const FTransform& Transform, USceneComponent* Parent,
		FName SocketName, FName SoundId, float Duration, float VolumeMultiplier, float PitchMultiplier);
	void StopAt(int32 Index);
	void OnSoundFinished(UAudioComponent* Instance);
};
