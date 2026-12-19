#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/GAS/WcGameplayAbility.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboAutoTransitionTest,
	"GameAnimationSample.ComboSkill.AutoTransition",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FComboAutoTransitionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	AWcPlayerCharacter* Player = World->SpawnActor<AWcPlayerCharacter>();
	if (!TestNotNull(TEXT("Combo owner"), Player))
	{
		return false;
	}
	UWcAscComponent* ASC = Player->GetASCComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	UComboSystemComponent* Component = Player->GetComboSystemComponent();
	UComboSystemAsset* Asset = NewObject<UComboSystemAsset>();
	Asset->ComboNodes.SetNum(4);
	auto& Root = Asset->ComboNodes[0];
	auto& First = Asset->ComboNodes[1];
	auto& Second = Asset->ComboNodes[2];
	auto& Other = Asset->ComboNodes[3];
	Root.NodeName = TEXT("root");
	First.NodeName = TEXT("First");
	Second.NodeName = TEXT("Second");
	Other.NodeName = TEXT("Other");
	First.AbilityClass = Second.AbilityClass = Other.AbilityClass = UWcGameplayAbility::StaticClass();

	auto AddAuto = [](FComboNodeInfoData& From, FName To, int32 Priority) -> FComboNodeTransition&
	{
		auto& Edge = From.Transitions.AddDefaulted_GetRef();
		Edge.Type = EComboTransitionType::Auto;
		Edge.TargetSlotName = To;
		Edge.Priority = Priority;
		return Edge;
	};
	AddAuto(Root, Other.NodeName, 1);
	AddAuto(Root, First.NodeName, 2).Conditions.Add(NewObject<UComboNodeConditionBase>(Asset));
	AddAuto(Root, Other.NodeName, 2);
	AddAuto(Root, Other.NodeName, 3).Type = EComboTransitionType::InputTrans;
	AddAuto(Root, TEXT("Missing"), 4);
	AddAuto(First, First.NodeName, 5);
	AddAuto(First, Root.NodeName, 4);
	AddAuto(First, Other.NodeName, 3).Conditions.Add(nullptr);
	AddAuto(First, Second.NodeName, 1);
	AddAuto(Second, Other.NodeName, 1).Type = EComboTransitionType::InputTrans;
	auto& Conditional = AddAuto(Second, Other.NodeName, 2);
	Conditional.Conditions.Add(NewObject<UComboNodeConditionBase>(Asset));
	Conditional.Conditions.Add(nullptr);

	Component->InitRunTimeDataFromAsset(Asset);
	auto TickCombo = [Component]()
	{
		Component->TickComponent(1.f / 60.f, LEVELTICK_All, &Component->PrimaryComponentTick);
		return Component->GetCurrentActiveComboNodePtr();
	};
	TestTrue(TEXT("One hop, highest priority, first tie wins"), TickCombo() == Component->RuntimeNodeByName.FindRef(First.NodeName));
	const auto* Spec = ASC->FindAbilitySpecFromClass(UWcGameplayAbility::StaticClass());
	TestTrue(TEXT("Target ability activated through GAS"), Spec && Spec->IsActive());
	TestTrue(TEXT("Skip self, missing ability and invalid condition"), TickCombo() == Component->RuntimeNodeByName.FindRef(Second.NodeName));
	TestTrue(TEXT("All conditions required, no input trigger or root fallback"), TickCombo() == Component->RuntimeNodeByName.FindRef(Second.NodeName));
	auto& Edges = Component->RuntimeNodeByName.FindChecked(Second.NodeName)->StaticData.Transitions;
	auto* AutoEdge = Edges.FindByPredicate([](const FComboNodeTransition& Edge) { return Edge.Type == EComboTransitionType::Auto; });
	if (!AutoEdge || AutoEdge->Conditions.IsEmpty()) return false;
	AutoEdge->Conditions.Last() = NewObject<UComboNodeConditionBase>(Asset);
	TestTrue(TEXT("Conditions are checked again next tick"), TickCombo() == Component->RuntimeNodeByName.FindRef(Other.NodeName));
	ASC->CancelAllAbilities();
	return true;
}
#endif
