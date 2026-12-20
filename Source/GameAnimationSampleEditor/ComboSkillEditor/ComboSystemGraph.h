// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "EdGraph/EdGraph.h"
#include "ComboSystemGraph.generated.h"

class UComboSystemComponent;
class UComboSystemGraphEdge;

UCLASS()
class UComboSystemGraph : public UEdGraph
{
	GENERATED_BODY()

public:
	// Pages share a single runtime flow. Only the main graph stores the page list.
	UPROPERTY()
	FString PageName = TEXT("主图");

	static TArray<UComboSystemGraph*> GetPages(const UEdGraph* Graph);
	static TArray<UEdGraphNode*> GetFlowNodes(const UEdGraph* Graph);

	// Editor-only view state. Never serialize the PIE instance into the asset.
	void UpdateDebugView(UComboSystemComponent* Target);
	FName ActiveSlot;
	TWeakObjectPtr<UComboSystemGraphEdge> RecentEdge;
	TWeakObjectPtr<UEdGraphNode> PreviewNode;
	TWeakObjectPtr<UComboSystemGraphEdge> PreviewEdge;
private:
	FName LastSource;
	FName LastTarget;
};
