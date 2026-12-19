// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemGraphNodeDetailCustomization.h"

#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphNode.h"
#include "DetailLayoutBuilder.h"
#include "GameAnimationSample/ComboSystem/ComboSystemDefinition.h"
#include "PropertyHandle.h"

TSharedRef<IDetailCustomization> FComboSystemGraphNodeDetailCustomization::MakeInstance()
{
	return MakeShared<FComboSystemGraphNodeDetailCustomization>();
}

void FComboSystemGraphNodeDetailCustomization::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
{
	TArray<TWeakObjectPtr<UObject>> ObjectsBeingCustomized;
	DetailBuilder.GetObjectsBeingCustomized(ObjectsBeingCustomized);
	if (ObjectsBeingCustomized.ContainsByPredicate([](const TWeakObjectPtr<UObject>& Object)
	{
		return Object.IsValid() && (Object->IsA<UComboSystemGraphEntryNode>() || Object->IsA<UComboSystemGraphJumpNode>());
	}))
	{
		DetailBuilder.HideProperty(GET_MEMBER_NAME_CHECKED(UComboSystemGraphNode, NodeData));
		return;
	}

	const TSharedRef<IPropertyHandle> NodeDataHandle = DetailBuilder.GetProperty(GET_MEMBER_NAME_CHECKED(UComboSystemGraphNode, NodeData));
	const TSharedPtr<IPropertyHandle> TransitionsHandle = NodeDataHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FComboNodeInfoData, Transitions));

	if (TransitionsHandle.IsValid())
	{
		if (IDetailPropertyRow* TransitionsRow = DetailBuilder.EditDefaultProperty(TransitionsHandle))
		{
			TransitionsRow->IsEnabled(false);
		}
	}
}
