// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraphSchema.h"
#include "ComboSystemGraphSchema.generated.h"

class UComboSystemGraphNode;

USTRUCT()
struct FComboGraphSchemaAction_NewNode : public FEdGraphSchemaAction
{
	GENERATED_BODY()

	FComboGraphSchemaAction_NewNode()
		: FEdGraphSchemaAction()
	{
	}

	FComboGraphSchemaAction_NewNode(const FText& InNodeCategory, const FText& InMenuDesc, const FText& InToolTip, const int32 InGrouping)
		: FEdGraphSchemaAction(InNodeCategory, InMenuDesc, InToolTip, InGrouping)
	{
	}

	bool bCreateEntryNode = false;
	bool bCreateJumpNode = false;
	FGuid JumpTargetNodeGuid;

	virtual UEdGraphNode* PerformAction(UEdGraph* ParentGraph, UEdGraphPin* FromPin, const FVector2D Location, bool bSelectNewNode = true) override;
};

UCLASS()
class UComboSystemGraphSchema : public UEdGraphSchema
{
	GENERATED_BODY()

public:
	virtual FConnectionDrawingPolicy* CreateConnectionDrawingPolicy(int32 Back, int32 Front, float Zoom,
		const FSlateRect& Clip, FSlateWindowElementList& Elements, UEdGraph* Graph) const override;
	static UComboSystemGraphNode* ResolveTargetSlot(const UEdGraphNode* Node);
	virtual TSharedPtr<FEdGraphSchemaAction> GetCreateCommentAction() const override;
	static bool CanUseJumpTarget(const class UComboSystemGraphJumpNode* JumpNode, const UComboSystemGraphNode* TargetSlot);
	virtual void GetGraphContextActions(FGraphContextMenuBuilder& ContextMenuBuilder) const override;
	virtual const FPinConnectionResponse CanCreateConnection(const UEdGraphPin* A, const UEdGraphPin* B) const override;
	virtual bool TryCreateConnection(UEdGraphPin* A, UEdGraphPin* B) const override;
	virtual bool CreateAutomaticConversionNodeAndConnections(UEdGraphPin* A, UEdGraphPin* B) const override;

private:
	bool CreateTransitionConnection(UEdGraphPin* A, UEdGraphPin* B) const;
};
