// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphNode.h"
#include "GameAnimationSample/ComboSystem/ComboSystemDefinition.h"
#include "ComboSystemGraphEdge.generated.h"

UCLASS()
class UComboSystemGraphEdge : public UEdGraphNode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Combo")
	FComboNodeTransition TransitionData;

	UPROPERTY()
	FGuid SourceNodeGuid;

	UPROPERTY()
	FGuid TargetNodeGuid;

	UPROPERTY()
	FName SourcePinName;

	UPROPERTY()
	FName TargetPinName;

	UPROPERTY()
	float EdgeAlpha = 0.5f;

	UPROPERTY()
	float EdgeYOffset = 0.0f;

	virtual void AllocateDefaultPins() override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	FString GetTriggerLabel() const;
	FString GetConditionLabel() const;
	virtual FLinearColor GetNodeTitleColor() const override;
	virtual void GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const override;
	virtual void DestroyNode() override;
	void CopyTransitionSettings();
	void PasteTransitionSettings();

private:
	void BreakLinkedPins();
};
