#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UEdGraphNode;
class SGraphEditor;
class UComboSystemComponent;
class UComboSystemGraph;

class SComboFlowDebugBar : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_OneParam(FReply, FOnComboLocate, TWeakObjectPtr<UEdGraphNode>);
	SLATE_BEGIN_ARGS(SComboFlowDebugBar) {}
		SLATE_EVENT(FOnComboLocate, OnLocate)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void SetPage(UComboSystemGraph* InGraph, TSharedPtr<SGraphEditor> InEditor);
	virtual ~SComboFlowDebugBar() override;
	virtual void Tick(const FGeometry& Geometry, double Now, float DeltaTime) override;

private:
	FOnComboLocate OnLocate;
	TWeakObjectPtr<UComboSystemGraph> Graph;
	TWeakObjectPtr<UComboSystemComponent> Target;
	TWeakPtr<SGraphEditor> Editor;
	double NextSearch = 0;
	TArray<UComboSystemComponent*> GetTargets() const;
	FText GetStatus() const;
	TSharedRef<SWidget> TargetMenu();
	TSharedRef<SWidget> HistoryMenu();
	FReply Locate();
};
