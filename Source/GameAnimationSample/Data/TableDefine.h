#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameAnimationSample/Camera/FocusTypes.h"
#include "GameAnimationSample/HitSystem/BackForceComponent.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"
#include "GameAnimationSample/HitSystem/HitTimeDilation.h"
#include "TableDefine.generated.h"

class AWcCharacter;
class UCharacterAnimationConfig;
class UNiagaraSystem;
class USkeletalMesh;
class USoundBase;

UENUM(BlueprintType)
enum class EGameTable : uint8
{
	Monster = 0 UMETA(DisplayName = "怪物表"),
	HitEffect = 1 UMETA(DisplayName = "命中效果表")
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FHitVFXEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="特效系统"))
	TObjectPtr<UNiagaraSystem> System = nullptr;

	// Local +X points along the hit normal.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="相对命中点变换"))
	FTransform RelativeTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="持续时间（0 为自然结束）", ClampMin="0", Units="s"))
	float Duration = 0.f;
};

USTRUCT(BlueprintType, meta=(DisplayName="命中音效配置"))
struct GAMEANIMATIONSAMPLE_API FHitSFXEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="音效资源"))
	TObjectPtr<USoundBase> Sound = nullptr;

	/** 局部 X 轴沿命中法线，只使用位置和旋转。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="相对命中点变换"))
	FTransform RelativeTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="音量倍率", ClampMin="0"))
	float VolumeMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="音高倍率", ClampMin="0.01"))
	float PitchMultiplier = 1.f;

	/** 循环音效需设置正数，避免命中后持续播放。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="持续时间（0 为自然结束）", ClampMin="0", Units="s"))
	float Duration = 0.f;

	bool CanPlay() const;
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FHitEffectTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="伤害值", ClampMin="0"))
	float Damage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="冲击力"))
	EHitImpact Impact = EHitImpact::Light;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="启用击退"))
	bool bEnableBackForce = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="击退配置", EditCondition="bEnableBackForce"))
	FBackForceSettings BackForce;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="命中特效", TitleProperty="System"))
	TArray<FHitVFXEntry> HitVFXs;

	/** 命中时在命中点同时播放所有有效音效，留空时不播放。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="命中音效", TitleProperty="Sound"))
	TArray<FHitSFXEntry> HitSFXs;

	/** 留空时不触发时缓。命中通过判定后生效，包括伤害被完全吸收和致命命中。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Hit", meta=(DisplayName="命中时缓", TitleProperty="Target"))
	TArray<FHitTimeDilationEntry> HitTimeDilations;

	bool HasHitEffects() const;
	void PostSerialize(const FArchive& Ar)
	{
		if (Ar.IsLoading() && HitVFX)
		{
			if (HitVFXs.IsEmpty())
			{
				HitVFXs.AddDefaulted_GetRef().System = HitVFX;
			}
			HitVFX = nullptr;
		}
	}

private:
	// Preserve the serialized name of the original single-system column.
	UPROPERTY(meta=(HideFromDataTableEditorColumn))
	TObjectPtr<UNiagaraSystem> HitVFX = nullptr;
};

template<>
struct TStructOpsTypeTraits<FHitEffectTableRow> : TStructOpsTypeTraitsBase2<FHitEffectTableRow>
{
	enum { WithPostSerialize = true };
};

// RowName is the monster ID.
USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FMonsterTableRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "怪物名称"))
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "怪物类"))
	TSoftClassPtr<AWcCharacter> MonsterClass;

	// Optional appearance. The character's original mesh drives animation and collision.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "骨骼网格体"))
	TSoftObjectPtr<USkeletalMesh> SkeletalMesh;

	// Required for different skeletons. Enter the key from ABP_GenericRetarget.IKRetargeter_Map.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "重定向标签"))
	FName RetargetTag = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "动画配置库"))
	TObjectPtr<UCharacterAnimationConfig> AnimationConfig;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Monster", meta = (DisplayName = "初始生命值", ClampMin = "0"))
	float InitialHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Monster", meta=(DisplayName="被锁定配置"))
	FFocusTargetConfig FocusTarget;
};
