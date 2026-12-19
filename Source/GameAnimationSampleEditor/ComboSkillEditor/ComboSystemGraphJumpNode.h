#pragma once

#include "CoreMinimal.h"
#include "ComboSystemGraphNode.h"
#include "ComboSystemGraphJumpNode.generated.h"

UCLASS()
class UComboSystemGraphJumpNode : public UComboSystemGraphNode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "跳转", meta = (DisplayName = "目标技能槽", GetOptions = "GetTargetSlotOptions"))
	FName TargetSlotName;

	UPROPERTY()
	FGuid TargetSlotGuid;

	UFUNCTION()
	TArray<FString> GetTargetSlotOptions() const;

	UComboSystemGraphNode* GetTargetSlot() const;
	virtual void AllocateDefaultPins() override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FLinearColor GetNodeTitleColor() const override;
	virtual bool GetCanRenameNode() const override { return false; }
	virtual void GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
};
