// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphEdge.h"

#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_Attribute.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_ComboCount.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_ElapsedTime.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_GameplayTag.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_InputDirection.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_IsInAir.h"
#include "ScopedTransaction.h"
#include "ToolMenu.h"
#include "EdGraph/EdGraph.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	FComboNodeTransition TransitionSettingsClipboard;
	bool bHasTransitionSettingsClipboard = false;
	TArray<TStrongObjectPtr<UComboNodeConditionBase>> TransitionConditionClipboard;
}

void UComboSystemGraphEdge::AllocateDefaultPins()
{
	Pins.Reset();
}

FText UComboSystemGraphEdge::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return FText::FromString(GetTriggerLabel());
}

FString UComboSystemGraphEdge::GetTriggerLabel() const
{
	switch (TransitionData.Type)
	{
	case EComboTransitionType::Auto: return TEXT("自动跳转");
	case EComboTransitionType::InputTrans:
		return TransitionData.InputTag.IsValid() ? TEXT("输入  ") + TransitionData.InputTag.ToString() : TEXT("输入未设置");
	default: return TEXT("无效流转");
	}
}

namespace
{
	FString DescribeCondition(UComboNodeConditionBase* Condition)
	{
		if (!IsValid(Condition)) return TEXT("缺失条件");
		if (const auto* C = Cast<UComboCondition_ElapsedTime>(Condition))
			return FString::Printf(TEXT("停留 ≥ %g 秒"), C->MinSeconds);
		if (const auto* C = Cast<UComboCondition_ComboCount>(Condition))
			return FString::Printf(TEXT("段数 ≥ %d"), C->Minimum);
		if (const auto* C = Cast<UComboCondition_IsInAir>(Condition))
			return C->bInAir ? TEXT("空中") : TEXT("地面");
		if (const auto* C = Cast<UComboCondition_InputDirection>(Condition))
			return FString::Printf(TEXT("方向 %s（死区 %g）"), *StaticEnum<EComboInputDirection>()->GetDisplayNameTextByValue(static_cast<int64>(C->Direction)).ToString(), C->DeadZone);
		if (const auto* C = Cast<UComboCondition_Attribute>(Condition))
			return C->Attribute.IsValid() ? FString::Printf(TEXT("%s %s %g"), *C->Attribute.GetName(), C->bAtLeast ? TEXT("≥") : TEXT("<"), C->Threshold) : TEXT("属性未设置");
		if (const auto* C = Cast<UComboCondition_GameplayTag>(Condition))
			return C->Query.IsEmpty() ? TEXT("标签查询未设置") : TEXT("标签 ") + C->Query.GetDescription();
		return Condition->GetConditionDebugDisplayName();
	}
}

FString UComboSystemGraphEdge::GetConditionLabel() const
{
	const auto& Conditions = TransitionData.Conditions;
	if (Conditions.IsEmpty()) return TEXT("无条件");
	FString Text = Conditions.Num() == 1 ? TEXT("条件  ") :
		(TransitionData.ConditionMatch == EComboConditionMatch::Any ? TEXT("任一满足  ") : TEXT("全部满足  "));
	for (int32 Index = 0; Index < Conditions.Num(); ++Index)
	{
		if (Index) Text += TEXT("\n");
		Text += DescribeCondition(Conditions[Index]);
	}
	return Text;
}

FLinearColor UComboSystemGraphEdge::GetNodeTitleColor() const
{
	return FLinearColor(0.62f, 0.28f, 0.08f, 1.0f);
}

void UComboSystemGraphEdge::GetNodeContextMenuActions(UToolMenu* Menu, UGraphNodeContextMenuContext* Context) const
{
	Super::GetNodeContextMenuActions(Menu, Context);
	FToolMenuSection& Section = Menu->AddSection(TEXT("ComboTransition"), NSLOCTEXT("ComboSystemGraph", "TransitionMenu", "过渡"));
	Section.AddMenuEntry(
		TEXT("CopyTransitionSettings"),
		NSLOCTEXT("ComboSystemGraph", "CopyTransitionSettings", "复制过渡设置"),
		NSLOCTEXT("ComboSystemGraph", "CopyTransitionSettingsTooltip", "复制触发方式、输入标签、优先级和条件。"),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateUObject(const_cast<UComboSystemGraphEdge*>(this), &UComboSystemGraphEdge::CopyTransitionSettings)));
	Section.AddMenuEntry(
		TEXT("PasteTransitionSettings"),
		NSLOCTEXT("ComboSystemGraph", "PasteTransitionSettings", "粘贴过渡设置"),
		NSLOCTEXT("ComboSystemGraph", "PasteTransitionSettingsTooltip", "将已复制的过渡设置应用到此过渡，目标技能槽保持不变。"),
		FSlateIcon(),
		FUIAction(
			FExecuteAction::CreateUObject(const_cast<UComboSystemGraphEdge*>(this), &UComboSystemGraphEdge::PasteTransitionSettings),
			FCanExecuteAction::CreateLambda([]() { return bHasTransitionSettingsClipboard; })));
}

void UComboSystemGraphEdge::CopyTransitionSettings()
{
	TransitionSettingsClipboard = TransitionData;
	TransitionSettingsClipboard.Conditions.Reset();
	TransitionConditionClipboard.Reset();
	for (UComboNodeConditionBase* Condition : TransitionData.Conditions)
	{
		if (Condition)
		{
			UComboNodeConditionBase* ConditionCopy = DuplicateObject<UComboNodeConditionBase>(Condition, GetTransientPackage());
			TransitionSettingsClipboard.Conditions.Add(ConditionCopy);
			TransitionConditionClipboard.Emplace(ConditionCopy);
		}
	}
	bHasTransitionSettingsClipboard = true;
}

void UComboSystemGraphEdge::PasteTransitionSettings()
{
	if (!bHasTransitionSettingsClipboard)
	{
		return;
	}

	const FScopedTransaction Transaction(NSLOCTEXT("ComboSystemGraph", "PasteTransitionSettingsTransaction", "粘贴过渡设置"));
	Modify();
	TransitionData.Type = TransitionSettingsClipboard.Type;
	TransitionData.InputTag = TransitionSettingsClipboard.InputTag;
	TransitionData.Priority = TransitionSettingsClipboard.Priority;
	TransitionData.ConditionMatch = TransitionSettingsClipboard.ConditionMatch;
	TransitionData.Conditions.Reset();
	for (const TStrongObjectPtr<UComboNodeConditionBase>& Condition : TransitionConditionClipboard)
	{
		if (Condition.IsValid())
		{
			TransitionData.Conditions.Add(DuplicateObject<UComboNodeConditionBase>(Condition.Get(), this));
		}
	}
	if (UEdGraph* Graph = GetGraph())
	{
		Graph->NotifyGraphChanged();
	}
}

void UComboSystemGraphEdge::DestroyNode()
{
	BreakLinkedPins();
	Super::DestroyNode();
}

void UComboSystemGraphEdge::BreakLinkedPins()
{
	UEdGraph* Graph = GetGraph();
	if (!Graph)
	{
		return;
	}

	UEdGraphPin* SourcePin = nullptr;
	UEdGraphPin* TargetPin = nullptr;

	for (UEdGraphNode* GraphNode : Graph->Nodes)
	{
		if (!GraphNode)
		{
			continue;
		}

		if (GraphNode->NodeGuid == SourceNodeGuid)
		{
			SourcePin = GraphNode->FindPin(SourcePinName, EGPD_Output);
		}
		else if (GraphNode->NodeGuid == TargetNodeGuid)
		{
			TargetPin = GraphNode->FindPin(TargetPinName, EGPD_Input);
		}
	}

	if (SourcePin && TargetPin && SourcePin->LinkedTo.Contains(TargetPin))
	{
		SourcePin->BreakLinkTo(TargetPin);
	}
}
