#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameAnimationSample/HitSystem/DamageHitTypes.h"
#include "WcBoneHitReactionConfig.generated.h"

class UAnimSequence;
class USkeletalMesh;

USTRUCT(BlueprintType, meta=(DisplayName="受影响骨骼"))
struct GAMEANIMATIONSAMPLE_API FWcBoneHitLink
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="骨骼"))
	FName Bone = NAME_None;

	/** 这一节的局部旋转贡献，父骨骼的旋转还会传递给子骨骼。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="自身旋转权重", ClampMin="0", ClampMax="1"))
	float Weight = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="响应延迟", ClampMin="0", Units="s"))
	float Delay = 0.f;
};

USTRUCT(BlueprintType, meta=(DisplayName="受击继承规则"))
struct GAMEANIMATIONSAMPLE_API FWcBoneHitInheritance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="起始骨骼"))
	FName Bone = NAME_None;

	/** 只控制本部位从父级传入的受击旋转。0 阻断，1 完全继承，保留本骨骼自身受击。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="旋转继承权重", ClampMin="0", ClampMax="1"))
	float InheritWeight = 1.f;

	/** 0 保持当前基础动画中的关节位置，1 随父级移动。直接补偿局部位移可能改变骨长。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="位置继承权重", ClampMin="0", ClampMax="1"))
	float PositionInheritWeight = 1.f;
};

USTRUCT(BlueprintType, meta=(DisplayName="受击部位"))
struct GAMEANIMATIONSAMPLE_API FWcBoneHitRegion
{
	GENERATED_BODY()

	/** 从命中骨骼向父级查找，使用最近匹配的部位。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="命中骨骼"))
	TArray<FName> HitBones;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="受影响骨骼", TitleProperty="Bone"))
	TArray<FWcBoneHitLink> Links;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="峰值角度", ClampMin="0", Units="deg"))
	float PeakAngle = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="恢复时间", ClampMin="0.01", Units="s"))
	float RecoveryTime = 0.3f;

	/** 未配置的骨骼完全继承。沿骨骼链逐级相乘，重复骨骼只读取第一项。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="受击继承控制", TitleProperty="Bone"))
	TArray<FWcBoneHitInheritance> InheritanceOverrides = {};

	float GetInheritWeight(FName Bone, bool bPosition = false) const
	{
		const auto* Rule = InheritanceOverrides.FindByPredicate([Bone](const auto& Entry) { return Entry.Bone == Bone; });
		return Rule ? FMath::Clamp(bPosition ? Rule->PositionInheritWeight : Rule->InheritWeight, 0.f, 1.f) : 1.f;
	}
};

/** 未指定资产时使用 UEFN Mannequin 的默认配置。 */
UCLASS(BlueprintType, meta=(DisplayName="骨骼受击配置"))
class GAMEANIMATIONSAMPLE_API UWcBoneHitReactionConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UWcBoneHitReactionConfig();

	/** 从实际命中骨骼开始向根查找，预览与运行时使用相同的匹配顺序。 */
	int32 FindRegion(const USkeletalMesh* Mesh, FName Bone) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="冲击等级倍率"))
	TMap<EHitImpact, float> ImpactScales;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="受击部位"))
	TArray<FWcBoneHitRegion> Regions;

	/** 连续受击时，单根骨骼叠加旋转的上限。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="骨骼受击", meta=(DisplayName="单骨骼旋转上限", ClampMin="0", ClampMax="90", Units="deg"))
	float MaxBoneAngle = 15.f;

#if WITH_EDITORONLY_DATA
	/** 仅用于受击配置编辑器。清空后使用默认人偶。 */
	UPROPERTY(EditAnywhere, Category="预览", meta=(DisplayName="预览模型"))
	TSoftObjectPtr<USkeletalMesh> PreviewMesh;

	/** 清空或骨架不兼容时使用模型的参考姿势。 */
	UPROPERTY(EditAnywhere, Category="预览", meta=(DisplayName="基础动画"))
	TSoftObjectPtr<UAnimSequence> PreviewAnimation;

	/** 基础动画采样时间，独立于受击时间轴。 */
	UPROPERTY(EditAnywhere, Category="预览", meta=(DisplayName="采样时间", ClampMin="0", Units="s"))
	float PreviewTime = 0.f;
#endif
};
