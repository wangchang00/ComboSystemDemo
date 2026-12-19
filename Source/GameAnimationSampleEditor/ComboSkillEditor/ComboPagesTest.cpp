#include "ComboSystemAssetEditor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphSchema.h"
#include "GameAnimationSample/ComboSystem/ComboSystemAsset.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_ElapsedTime.h"
#include "GameAnimationSample/ComboSystem/Condition/ComboCondition_ComboCount.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboPagesTest, "GameAnimationSample.ComboSkill.Pages", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FComboPagesTest::RunTest(const FString&)
{
	auto* Asset = NewObject<UComboSystemAsset>(GetTransientPackage(), NAME_None, RF_Transient | RF_Transactional);
	auto Ed = MakeShared<FComboSystemAssetEditor>();
	Ed->InitComboSystemAssetEditor(EToolkitMode::Standalone, nullptr, Asset);
	ON_SCOPE_EXIT { Ed->CloseWindow(EAssetEditorCloseReason::CloseAllAssetEditors); };

	auto* Main = Ed->ActiveGraph.Get();
	auto AddSlot = [](UComboSystemGraph* Page, int X) {
		FComboGraphSchemaAction_NewNode Action;
		return CastChecked<UComboSystemGraphNode>(Action.PerformAction(Page, nullptr, FVector2D(X, 0), false));
	};
	auto* A = AddSlot(Main, 390);
	A->OnRenameNode(TEXT("起手"));

	Ed->AddPage();
	auto* Page = Ed->ActiveGraph.Get();
	if (!TestTrue(TEXT("Page created"), Page != Main && Main->SubGraphs.Contains(Page))) return false;
	FText Error;
	TestFalse(TEXT("Duplicate page rejected"), Ed->VerifyPageName(FText::FromString(TEXT("主图")), Error, Page));
	Ed->RenamePage(FText::FromString(TEXT("空中连段")), ETextCommit::OnEnter, Page);
	auto* B = AddSlot(Page, 400);
	B->OnRenameNode(TEXT("挑空"));
	auto* Entry = Cast<UComboSystemGraphEntryNode>(Page->Nodes[0]);
	if (!TestNotNull(TEXT("New page entry"), Entry)) return false;
	if (!TestTrue(TEXT("Entry to slot"), Page->GetSchema()->TryCreateConnection(Entry->GetOutputPins()[0], B->GetInputPin()))) return false;
	auto* Input = CastChecked<UComboSystemGraphEdge>(Page->Nodes.Last());
	Input->TransitionData.InputTag = FGameplayTag::RequestGameplayTag(TEXT("Input.Attack.Main"));
	Input->TransitionData.Priority = 5;
	TestTrue(TEXT("Input visible"), Input->GetTriggerLabel().Contains(TEXT("Input.Attack.Main")));

	FComboGraphSchemaAction_NewNode Action;
	Action.bCreateJumpNode = true;
	Action.JumpTargetNodeGuid = A->NodeGuid;
	auto* Jump = CastChecked<UComboSystemGraphJumpNode>(Action.PerformAction(Page, nullptr, FVector2D(920, 140), false));
	TestTrue(TEXT("Cross page jump"), Jump->GetTargetSlot() == A);
	if (!TestTrue(TEXT("Link jump"), Page->GetSchema()->TryCreateConnection(B->GetOutputPins()[0], Jump->GetInputPin()))) return false;
	auto* Edge = CastChecked<UComboSystemGraphEdge>(Page->Nodes.Last());
	Edge->TransitionData.Type = EComboTransitionType::Auto;
	Edge->TransitionData.Priority = 12;
	Edge->TransitionData.Conditions.Add(NewObject<UComboCondition_ElapsedTime>(Edge));
	Edge->TransitionData.Conditions.Add(NewObject<UComboCondition_ComboCount>(Edge));
	Page->NotifyGraphChanged();
	TestTrue(TEXT("Condition values"), Edge->GetConditionLabel().Contains(TEXT("0.2")) && Edge->GetConditionLabel().Contains(TEXT("段数")));
	TestTrue(TEXT("Compiled"), Asset->ComboNodes.Num() == 3 && Asset->ComboNodes[0].Transitions.Num() == 1
		&& Asset->ComboNodes[2].Transitions.Num() == 1 && Asset->ComboNodes[2].Transitions[0].TargetSlotName == TEXT("起手"));

	Ed->FilterOutline(FText::FromString(TEXT("起手")));
	Ed->CommitSearch(FText::FromString(TEXT("起手")), ETextCommit::OnEnter);
	TestTrue(TEXT("Search switched"), Ed->ActiveGraph == Main);
	auto* Clone = AddSlot(Main, 900);
	Clone->NodeData.NodeName = B->NodeData.NodeName;
	Main->NotifyGraphChanged();
	TestTrue(TEXT("Protect inactive page name"), B->NodeData.NodeName == TEXT("挑空") && Clone->NodeData.NodeName != B->NodeData.NodeName);
	Clone->DestroyNode();
	Main->NotifyGraphChanged();
	A->OnRenameNode(TEXT("升龙"));
	TestTrue(TEXT("Cross rename"), Edge->TransitionData.TargetSlotName == TEXT("升龙"));
	Ed->FilterOutline(FText::GetEmpty());
	Ed->OpenPage(Page);
	TestTrue(TEXT("Active page"), Ed->ActiveGraph == Page);
	TestTrue(TEXT("Cross graph raw pins disallowed"), Page->GetSchema()->CanCreateConnection(A->GetOutputPins()[0], B->GetInputPin()).Response == CONNECT_RESPONSE_DISALLOW);
	TestEqual(TEXT("Page title"), Ed->GetPageTitle().ToString(), FString(TEXT("空中连段")));
	return true;
}
#endif
