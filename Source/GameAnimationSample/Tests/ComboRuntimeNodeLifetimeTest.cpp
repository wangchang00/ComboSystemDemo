#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboRuntimeNodeLifetimeTest,
	"GameAnimationSample.ComboSkill.RuntimeNodeLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FComboRuntimeNodeLifetimeTest::RunTest(const FString& Parameters)
{
	UComboSystemComponent* Component = NewObject<UComboSystemComponent>();
	UComboSystemAsset* Asset = NewObject<UComboSystemAsset>();
	Asset->ComboNodes.SetNum(2);
	FComboNodeInfoData& Root = Asset->ComboNodes[0];
	FComboNodeInfoData& Attack = Asset->ComboNodes[1];
	Root.NodeName = TEXT("root");
	Attack.NodeName = TEXT("Attack");
	Root.Transitions.AddDefaulted_GetRef().TargetSlotName = Root.NodeName;
	Root.Transitions.AddDefaulted_GetRef().TargetSlotName = Attack.NodeName;
	Attack.Transitions.AddDefaulted_GetRef().TargetSlotName = Root.NodeName;
	Attack.Transitions.AddDefaulted_GetRef().TargetSlotName = TEXT("Missing");

	Component->InitRunTimeDataFromAsset(Asset);
	// Keep value copies alive across a rebuild, as a caller of GetCurrentActiveComboNode can.
	const FComboNodeInfoRunTimeData Snapshot = Component->GetCurrentActiveComboNode();
	const auto& Edges = Snapshot.StaticData.Transitions;
	if (!TestEqual(TEXT("Both root edges are present"), Edges.Num(), 2))
	{
		return false;
	}
	{
		const auto RootNode = Component->GetCurrentActiveComboNodePtr();
		const auto AttackNode = Edges[1].TargetSlotPtr.Pin();
		TestTrue(TEXT("Self-loop resolves to root"), Edges[0].TargetSlotPtr.Pin() == RootNode);
		if (!TestTrue(TEXT("Attack resolves"), AttackNode.IsValid()))
		{
			return false;
		}
		const auto& BackEdges = AttackNode->StaticData.Transitions;
		if (!TestEqual(TEXT("Both attack edges are present"), BackEdges.Num(), 2))
		{
			return false;
		}
		TestTrue(TEXT("Attack links back to root"), BackEdges[0].TargetSlotPtr.Pin() == RootNode);
		TestFalse(TEXT("Missing target is safe"), BackEdges[1].TargetSlotPtr.IsValid());
	}

	Component->InitRunTimeDataFromAsset(Asset);
	TestFalse(TEXT("Old self-referencing root released"), Edges[0].TargetSlotPtr.IsValid());
	TestFalse(TEXT("Old attack in cycle released"), Edges[1].TargetSlotPtr.IsValid());
	TestTrue(TEXT("Rebuilt graph has a root"), Component->GetCurrentActiveComboNodePtr().IsValid());
	return true;
}
#endif
