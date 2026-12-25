#pragma once

#include "CoreMinimal.h"
#include "EdGraphUtilities.h"
#include "SGraphNode.h"

class UComboSystemGraphEdge;
class UComboSystemGraphEntryNode;
class UComboSystemGraphNode;

class SComboSystemGraphNode : public SGraphNode
{
public:
	SLATE_BEGIN_ARGS(SComboSystemGraphNode) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, UEdGraphNode* InNode);
	virtual void MoveTo(const FVector2f& NewPosition, FNodeSet& NodeFilter, bool bMarkDirty = true) override;
	virtual bool RequiresSecondPassLayout() const override;
	virtual bool ShouldAllowCulling() const override;
	virtual void PerformSecondPassLayout(const TMap<UObject*, TSharedRef<SNode>>& InNodeToWidgetLookup) const override;

protected:
	virtual void UpdateGraphNode() override;
	virtual void AddPin(const TSharedRef<SGraphPin>& PinToAdd) override;
	virtual TSharedPtr<SGraphPin> CreatePinWidget(UEdGraphPin* Pin) const override;

private:
	bool IsSkillNode() const;
	bool GetPinAnchor(const TSharedRef<SGraphPin>& Pin, FVector2D& Anchor) const;
	bool GetTransitionSpline(FVector2D& Start, FVector2D& End, FVector2D& Tangent) const;
	bool IsLive() const;
	FText GetLabel() const;
	FText GetAbilityText() const;
	FText GetSummary() const;
	FSlateColor GetHeaderColor() const;
	FSlateColor GetCardBorderColor() const;
	bool VerifyTitleText(const FText& InText, FText& OutErrorMessage);
	void CommitTitleText(const FText& InText, ETextCommit::Type CommitInfo);
	bool IsTitleReadOnly() const;
	bool IsTitleSelected() const;
};

class FComboSystemGraphNodeFactory : public FGraphPanelNodeFactory
{
public:
	virtual TSharedPtr<SGraphNode> CreateNode(UEdGraphNode* Node) const override;
};
