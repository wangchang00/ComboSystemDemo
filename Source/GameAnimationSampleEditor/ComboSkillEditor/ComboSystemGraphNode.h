// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphNode.h"
#include "GameAnimationSample/ComboSystem/ComboSystemDefinition.h"
#include "ComboSystemGraphNode.generated.h"

UCLASS()
class UComboSystemGraphNode : public UEdGraphNode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Combo")
	FComboNodeInfoData NodeData;

	virtual void AllocateDefaultPins() override;
	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FLinearColor GetNodeTitleColor() const override;
	virtual void OnRenameNode(const FString& NewName) override;
	virtual bool CanUserDeleteNode() const override;
	virtual bool CanDuplicateNode() const override;
	virtual bool GetCanRenameNode() const override;
	virtual void GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const override;

	UEdGraphPin* GetInputPin() const;
	TArray<UEdGraphPin*> GetOutputPins() const;
	FText GetOutputPinLabel(FName PinName) const;
	void AddOutputPin();
	void RemoveOutputPin(FName PinName);
};
