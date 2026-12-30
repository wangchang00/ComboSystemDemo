#pragma once

#include "CoreMinimal.h"
#include "AnimGraphNode_Base.h"
#include "GameAnimationSample/Animation/BoneHit/AnimNode_WcBoneHitReaction.h"
#include "AnimGraphNode_WcBoneHitReaction.generated.h"

UCLASS(meta=(Keywords="Wc Bone Hit Reaction 局部骨骼受击"))
class GAMEANIMATIONSAMPLEEDITOR_API UAnimGraphNode_WcBoneHitReaction : public UAnimGraphNode_Base
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category="Settings")
	FAnimNode_WcBoneHitReaction Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;
	virtual FString GetNodeCategory() const override;
};
