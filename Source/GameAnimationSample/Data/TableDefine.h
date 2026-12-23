#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameAnimationSample/Camera/FocusTypes.h"
#include "GameAnimationSample/HitSystem/BackForceComponent.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"
#include "TableDefine.generated.h"

class AWcCharacter;
class UCharacterAnimationConfig;
class USkeletalMesh;

UENUM(BlueprintType)
enum class EGameTable : uint8
{
	Monster = 0 UMETA(DisplayName = "怪物表"),
	HitEffect = 1 UMETA(DisplayName = "命中效果表")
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
