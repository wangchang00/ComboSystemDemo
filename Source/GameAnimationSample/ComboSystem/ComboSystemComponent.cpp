// Fill out your copyright notice in the Description page of Project Settings.


#include "ComboSystemComponent.h"

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"


// Sets default values for this component's properties
UComboSystemComponent::UComboSystemComponent()
{
	// Set this component to be initialized when the game starts, and to be ticked every frame.  You can turn these features
	// off to improve performance if you don't need them.
	PrimaryComponentTick.bCanEverTick = true;

	// ...
}


FComboNodeInfoRunTimeData UComboSystemComponent::GetCurrentActiveComboNode()
{
	if (CurrentComboNodeInfoRunTimeData.IsValid())
	{
		return *CurrentComboNodeInfoRunTimeData.Get();
	}
	return FComboNodeInfoRunTimeData();
}

TSharedPtr<FComboNodeInfoRunTimeData> UComboSystemComponent::GetCurrentActiveComboNodePtr()
{
	return CurrentComboNodeInfoRunTimeData;
}

FComboNodeTransition UComboSystemComponent::GetCurrentNextTransitionFromInput(FGameplayTag InputTag)
{
	bool bFromRoot;
	const auto* Edge = FindTransition(EComboTransitionType::InputTrans, InputTag, bFromRoot);
	return Edge ? *Edge : FComboNodeTransition::InvalidTransition();
}

const FComboNodeTransition* UComboSystemComponent::FindTransition(EComboTransitionType Type, FGameplayTag InputTag, bool& bFromRoot) const
{
	auto Source = CurrentComboNodeInfoRunTimeData;
	bFromRoot = Source == RootComboNode;
	AWcPlayerCharacter* Owner = Cast<AWcPlayerCharacter>(GetOwner());
	if (!Source || !IsValid(Owner))
	{
		return nullptr;
	}

	const int64 InitialId = ActivationId;
	const auto Passes = [this, Owner, InitialId](UComboNodeConditionBase* Condition)
	{
		return ActivationId == InitialId && IsValid(Condition) && Condition->CheckCondition(Owner);
	};

	// Runtime edges are sorted once. Only input may try the root after local edges fail.
	while (Source)
	{
		for (const auto& Edge : Source->StaticData.Transitions)
		{
			if (Edge.Type != Type || (Type == EComboTransitionType::InputTrans && Edge.InputTag != InputTag))
			{
				continue;
			}
			const auto Target = Edge.TargetSlotPtr.Pin();
			if (!Target || !Target->StaticData.AbilityClass || (Type == EComboTransitionType::Auto && Target == Source))
			{
				continue;
			}

			const bool bPassed = Edge.Conditions.IsEmpty() || (Edge.ConditionMatch == EComboConditionMatch::Any
				? Algo::AnyOf(Edge.Conditions, Passes)
				: Algo::AllOf(Edge.Conditions, Passes));
			if (ActivationId != InitialId)
			{
				return nullptr;
			}
			if (bPassed)
			{
				return &Edge;
			}
		}

		if (Type != EComboTransitionType::InputTrans || bFromRoot || !Source->StaticData.bAllowRootFallback)
		{
			break;
		}
		Source = RootComboNode;
		bFromRoot = true;
	}
	return nullptr;
}

void UComboSystemComponent::EnterNode(const TSharedPtr<FComboNodeInfoRunTimeData>& Node, int32 NewCount)
{
	CurrentComboNodeInfoRunTimeData = Node;
	++ActivationId;
	ComboCount = NewCount;
	NodeElapsedTime = 0.f;
}

// Called when the game starts
void UComboSystemComponent::BeginPlay()
{
	Super::BeginPlay();
	// ...
	InitRunTimeDataFromAsset(ComboAsset);
	
	AWcPlayerCharacter* PlayerCharacter = Cast<AWcPlayerCharacter>(GetOwner());
	if (!PlayerCharacter)
		return;
	PlayerCharacter->GetInputManagerComp()->AddProcessInputDelegate(FProcessInputDelegate::FDelegate::CreateUObject(this,&UComboSystemComponent::ProcessComboSwitchFromInput));
	PlayerCharacter->GetASCComponent()->OnAbilityEnded.AddUObject(this,&UComboSystemComponent::ProcessOnNodeAbilityEnded);
}

void UComboSystemComponent::InitRunTimeDataFromAsset(UComboSystemAsset* Asset)
{
	AllRunTimeComboData.Reset();
	RuntimeNodeByName.Reset();
	CurrentComboNodeInfoRunTimeData.Reset();
	RootComboNode.Reset();
#if WITH_EDITOR
	DebugComboInputs.Reset();
	DebugLastInput = {};
	DebugHistory.Reset();
#endif

	if (Asset)
	{
		TArray<TSharedPtr<FComboNodeInfoRunTimeData>> RuntimeNodes;

		for (const FComboNodeInfoData& Node : Asset->ComboNodes)
		{
			TSharedPtr<FComboNodeInfoRunTimeData> RuntimeNode = MakeShared<FComboNodeInfoRunTimeData>(Node);
			RuntimeNodes.Add(RuntimeNode);
			RuntimeNodeByName.Add(Node.NodeName, RuntimeNode);
		}

		for (const TSharedPtr<FComboNodeInfoRunTimeData>& RuntimeNode : RuntimeNodes)
		{
			if (!RuntimeNode.IsValid())
			{
				continue;
			}

			RuntimeNode->StaticData.Transitions.StableSort([](const FComboNodeTransition& A, const FComboNodeTransition& B)
			{
				return A.Priority > B.Priority;
			});
			for (FComboNodeTransition& Transition : RuntimeNode->StaticData.Transitions)
			{
#if WITH_EDITOR
				if (Transition.Type == EComboTransitionType::InputTrans)
				{
					DebugComboInputs.Add(Transition.InputTag);
				}
#endif
				Transition.TargetSlotPtr = RuntimeNodeByName.FindRef(Transition.TargetSlotName);
				RuntimeNode->bHasAutoTransitions |= Transition.Type == EComboTransitionType::Auto;
			}

			AllRunTimeComboData.Add(*RuntimeNode);
			if (RuntimeNode->StaticData.NodeName == TEXT("root"))
			{
				RootComboNode = RuntimeNode;
			}
		}
	}
	EnterNode(RootComboNode, 0);
}

#if WITH_EDITOR
void UComboSystemComponent::TraceTransition(EComboDebugTrigger Trigger, const FComboDebugInput& Detail, bool bSucceeded, bool bRootFallback)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// Collapse repeated failures while a button is held or an automatic ability is unavailable.
	if (!bSucceeded && !DebugHistory.IsEmpty())
	{
		auto& Last = DebugHistory.Last();
		if (!Last.bSucceeded && Last.Trigger == Trigger && Last.Detail.Tag == Detail.Tag
			&& Last.Detail.From == Detail.From && Last.Detail.Target == Detail.Target
			&& Last.Detail.Result == Detail.Result && Now - Last.Time < 0.25f)
		{
			Last.Time = Now;
			return;
		}
	}
	if (DebugHistory.Num() >= 30)
	{
		DebugHistory.RemoveAt(0, 1, EAllowShrinking::No);
	}
	DebugHistory.Add(FComboDebugEvent{Now, Trigger, Detail, bSucceeded, bRootFallback});
}
#endif

void UComboSystemComponent::ProcessComboSwitchFromInput(const FInputActionValue& Value, FGameplayTag InputTag,ETriggerEvent Event)
{
	if (Event == ETriggerEvent::Triggered)
	{
		TSharedPtr<FComboNodeInfoRunTimeData> NodeData = GetCurrentActiveComboNodePtr();
#if WITH_EDITOR
		// Continuous movement and camera inputs should not overwrite the last combo attempt.
		auto RecordInput = [&](const TCHAR* Result, FName Target = NAME_None, bool bSuccess = false, bool bFallback = false)
		{
			if (DebugComboInputs.Contains(InputTag))
			{
				DebugLastInput = {InputTag, NodeData ? NodeData->StaticData.NodeName : NAME_None, Target, Result};
				TraceTransition(EComboDebugTrigger::Input, DebugLastInput, bSuccess, bFallback);
			}
		};
#endif
		
		if (!NodeData.IsValid() || (NodeData != RootComboNode && NodeData->StaticData.bEnableBlockWindow && !IsNodeCanBlock(InputTag)))
		{
#if WITH_EDITOR
			RecordInput(NodeData ? TEXT("打断窗口未放行") : TEXT("没有当前节点"));
#endif
			return;
		}
		bool bFromRoot;
		const auto* Edge = FindTransition(EComboTransitionType::InputTrans, InputTag, bFromRoot);
		if (Edge)
		{
#if WITH_EDITOR
			const FName TargetName = Edge->TargetSlotName;
#endif
			const bool res = TryActivateNode(Edge->TargetSlotPtr.Pin(), bFromRoot);
#if WITH_EDITOR
			RecordInput(res ? TEXT("激活成功") : TEXT("激活失败或技能已结束"), TargetName, res, bFromRoot && NodeData != RootComboNode);
#endif
			if (res)
			{
				Cast<AWcPlayerCharacter>(GetOwner())->GetInputManagerComp()->ClearPreInputCache();
			}
		}
#if WITH_EDITOR
		else
		{
			RecordInput(TEXT("没有满足条件的流转"));
		}
#endif
	}
}

void UComboSystemComponent::ProcessOnNodeAbilityEnded(const FAbilityEndedData& EndedData)
{
	if (CurrentComboNodeInfoRunTimeData.IsValid() && EndedData.AbilitySpecHandle.IsValid()
		&& CurrentComboNodeInfoRunTimeData->CurrentNodeSpec == EndedData.AbilitySpecHandle)
	{
#if WITH_EDITOR
		TraceTransition(EComboDebugTrigger::End, {{}, GetDebugCurrentName(), TEXT("root"),
			EndedData.bWasCancelled ? TEXT("技能取消") : TEXT("技能结束")}, true);
#endif
		EnterNode(RootComboNode, 0);
	}
}

bool UComboSystemComponent::ActiveComboNode(FComboNodeInfoRunTimeData NodeData)
{
#if WITH_EDITOR
	const FName From = GetDebugCurrentName();
#endif
	const bool bSuccess = TryActivateNode(RuntimeNodeByName.FindRef(NodeData.StaticData.NodeName), CurrentComboNodeInfoRunTimeData == RootComboNode);
#if WITH_EDITOR
	TraceTransition(EComboDebugTrigger::Direct, {{}, From, NodeData.StaticData.NodeName,
		bSuccess ? TEXT("激活成功") : TEXT("激活失败或技能已结束")}, bSuccess);
#endif
	return bSuccess;
}

bool UComboSystemComponent::TryActivateNode(const TSharedPtr<FComboNodeInfoRunTimeData>& TargetNode, bool bFromRoot)
{
	AWcPlayerCharacter* Owner = Cast<AWcPlayerCharacter>(GetOwner());
	UWcAscComponent* ASC = IsValid(Owner) ? Owner->GetASCComponent() : nullptr;
	if (!IsValid(ASC) || !TargetNode || !TargetNode->StaticData.AbilityClass)
	{
		return false;
	}

	// Snapshot before GAS synchronously ends the previous ability.
	const int32 NextCount = bFromRoot ? 1 : ComboCount + 1;

	const auto AbilityClass = TargetNode->StaticData.AbilityClass;
	const FGameplayAbilitySpec* ExistingSpec = ASC->FindAbilitySpecFromClass(AbilityClass);
	const FGameplayAbilitySpecHandle Handle = ExistingSpec ? ExistingSpec->Handle : ASC->GiveWcAbility(AbilityClass);

	// 重触发同一技能时，GAS 会在 TryActivateAbility 内同步结束旧技能。此时仍由旧节点处理结束回调。
	if (!Handle.IsValid() || !ASC->TryActivateAbility(Handle))
	{
		return false;
	}

	// 激活期间技能可能已经结束或被移除，重新查询 Spec，避免停在没有活跃技能的节点。
	const FGameplayAbilitySpec* ActivatedSpec = ASC->FindAbilitySpecFromHandle(Handle);
	if (!ActivatedSpec || !ActivatedSpec->IsActive())
	{
		EnterNode(RootComboNode, 0);
		return false;
	}

	TargetNode->CurrentNodeSpec = Handle;
	EnterNode(TargetNode, NextCount);
	return true;
}

void UComboSystemComponent::AddNodeBlockInput(FGameplayTag InputTag)
{
	NodeBlockInputTags.Add(InputTag);
}

void UComboSystemComponent::RemoveNodeBlockInput(FGameplayTag InputTag)
{
	for (auto it = NodeBlockInputTags.CreateIterator(); it; ++it)
	{
		FGameplayTag Tag = NodeBlockInputTags[it.GetIndex()];
		if (Tag == InputTag)
		{
			it.RemoveCurrent();
			return;
		}
	}
}

bool UComboSystemComponent::IsNodeCanBlock(FGameplayTag InputTag)
{
	return NodeBlockInputTags.Contains(InputTag);
}
// Called every frame
void UComboSystemComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                          FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!CurrentComboNodeInfoRunTimeData)
	{
		return;
	}
	NodeElapsedTime += DeltaTime;
	if (!CurrentComboNodeInfoRunTimeData->bHasAutoTransitions)
	{
		return;
	}

	// Defer the next node's automatic transitions until its next tick.
	bool bFromRoot;
	if (const auto* Edge = FindTransition(EComboTransitionType::Auto, FGameplayTag(), bFromRoot))
	{
#if WITH_EDITOR
		const FName From = GetDebugCurrentName();
		const FName To = Edge->TargetSlotName;
#endif
		[[maybe_unused]] const bool bSuccess = TryActivateNode(Edge->TargetSlotPtr.Pin(), bFromRoot);
#if WITH_EDITOR
		TraceTransition(EComboDebugTrigger::Auto, {{}, From, To, bSuccess ? TEXT("激活成功") : TEXT("激活失败或技能已结束")}, bSuccess);
#endif
	}
}

