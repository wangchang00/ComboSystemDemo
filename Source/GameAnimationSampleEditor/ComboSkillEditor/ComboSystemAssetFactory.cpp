// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemAssetFactory.h"

#include "ComboSystemGraph.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphSchema.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"

UComboSystemAssetFactory::UComboSystemAssetFactory()
{
	SupportedClass = UComboSystemAsset::StaticClass();
	bCreateNew = true;
	bEditAfterNew = true;
}

UObject* UComboSystemAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	UComboSystemAsset* NewAsset = NewObject<UComboSystemAsset>(InParent, Class, Name, Flags | RF_Transactional);

	FComboNodeInfoData RootNodeData;
	RootNodeData.NodeName = TEXT("root");
	NewAsset->ComboNodes.Add(RootNodeData);

	NewAsset->ComboGraph = NewObject<UComboSystemGraph>(NewAsset, TEXT("ComboGraph"), RF_Transactional);
	NewAsset->ComboGraph->Schema = UComboSystemGraphSchema::StaticClass();

	UComboSystemGraphEntryNode* EntryNode = NewObject<UComboSystemGraphEntryNode>(NewAsset->ComboGraph);
	EntryNode->SetFlags(RF_Transactional);
	EntryNode->NodeData.NodeName = TEXT("Entry_0");
	EntryNode->CreateNewGuid();
	EntryNode->PostPlacedNewNode();
	EntryNode->AllocateDefaultPins();
	NewAsset->ComboGraph->AddNode(EntryNode, true, false);

	return NewAsset;
}
