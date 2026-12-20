#pragma once

#include "Widgets/SCompoundWidget.h"

class UComboSystemGraphNode;
class UComboSystemGraphEdge;
class UEdGraphNode;
class SWcSkillViewport;

/** 图表内的动画预演。仅解析编辑器连线，不激活 GA 或执行游戏条件。 */
class SComboFlowPreview : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_OneParam(FOnFollow, UEdGraphNode*);
	SLATE_BEGIN_ARGS(SComboFlowPreview) {}
		SLATE_EVENT(FOnFollow, OnFollow)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	virtual ~SComboFlowPreview() override;
	void Start(UComboSystemGraphNode* Slot);
	void Reset();
	void Refresh();
private:
	friend class FComboPagesTest;
	struct FBranch
	{
		TWeakObjectPtr<UComboSystemGraphEdge> Edge;
		TWeakObjectPtr<UComboSystemGraphNode> Target;
		FString Label;
	};
	void ClearHighlight();
	void BuildBranches();
	void Play(UComboSystemGraphNode* Slot, UComboSystemGraphEdge* Edge);
	void Advance(bool bManual);
	void OnFinished();
	TSharedRef<SWidget> BranchMenu();
	struct FTiming { float Cut = -1.f; float Blend = 0.15f; };
	TMap<FGuid, FTiming> Timings;
	FGuid PreviewEdgeId;
	bool bLoopTransition = true;
	void OpenTransition();
	void EditTiming(float Cut, float Blend);
	TSharedRef<SWidget> MakeTransitionPanel();
	TSharedPtr<SWcSkillViewport> View;
	TWeakObjectPtr<UComboSystemGraphNode> First;
	TWeakObjectPtr<UComboSystemGraphNode> Current;
	TWeakObjectPtr<UComboSystemGraphEdge> Incoming;
	TMap<FGuid, FGuid> Choices;
	TSet<FGuid> Visited;
	TArray<FBranch> Branches;
	int32 Choice = 0;
	bool bChain = false;
	FString Status;
	FOnFollow OnFollow;
};
