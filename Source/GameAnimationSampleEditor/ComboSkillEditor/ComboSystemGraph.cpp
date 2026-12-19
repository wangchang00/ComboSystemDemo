// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"

#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"

TArray<UComboSystemGraph*> UComboSystemGraph::GetPages(const UEdGraph* Graph)
{
	TArray<UComboSystemGraph*> Pages;
	const auto* Asset = Graph ? Cast<UComboSystemAsset>(Graph->GetOuter()) : nullptr;
	auto* Main = Asset ? Cast<UComboSystemGraph>(Asset->ComboGraph) : nullptr;
	if (!Main) Main = Cast<UComboSystemGraph>(const_cast<UEdGraph*>(Graph));
	if (Main)
	{
		Pages.Add(Main);
		for (UEdGraph* Child : Main->SubGraphs)
		{
			if (auto* Page = Cast<UComboSystemGraph>(Child)) Pages.AddUnique(Page);
		}
	}
	return Pages;
}

TArray<UEdGraphNode*> UComboSystemGraph::GetFlowNodes(const UEdGraph* Graph)
{
	TArray<UEdGraphNode*> Result;
	for (auto* Page : GetPages(Graph))
	{
		for (UEdGraphNode* Node : Page->Nodes)
		{
			if (Node) Result.Add(Node);
		}
	}
	return Result;
}

void UComboSystemGraph::UpdateDebugView(UComboSystemComponent* Target)
{
	ActiveSlot = Target ? Target->GetDebugCurrentName() : NAME_None;
	FName From, To;
	if (Target)
	{
		const auto& History = Target->GetDebugHistory();
		for (int32 Index = History.Num() - 1; Index >= 0; --Index)
		{
			const auto& Event = History[Index];
			if (!Event.bSucceeded || Event.Trigger == EComboDebugTrigger::End) continue;
			if (Event.Trigger == EComboDebugTrigger::Direct) break;
			From = Event.bRootFallback ? FName(TEXT("root")) : Event.Detail.From;
			To = Event.Detail.Target;
			break;
		}
	}
	if (From == LastSource && To == LastTarget && (RecentEdge.IsValid() || To.IsNone())) return;
	LastSource = From;
	LastTarget = To;
	RecentEdge.Reset();
	if (To.IsNone()) return;

	// The schema allows one edge per resolved source/target pair, including jumps.
	for (UEdGraphNode* Node : Nodes)
	{
		auto* Edge = Cast<UComboSystemGraphEdge>(Node);
		if (!Edge || Edge->TransitionData.TargetSlotName != To) continue;
		for (UEdGraphNode* Candidate : Nodes)
		{
			auto* Slot = Cast<UComboSystemGraphNode>(Candidate);
			if (!Slot || Slot->NodeGuid != Edge->SourceNodeGuid) continue;
			if ((Slot->IsA<UComboSystemGraphEntryNode>() ? FName(TEXT("root")) : Slot->NodeData.NodeName) == From)
			{
				RecentEdge = Edge;
				return;
			}
		}
	}
}
