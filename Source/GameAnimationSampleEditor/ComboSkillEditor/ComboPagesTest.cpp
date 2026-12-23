#include "ComboSystemAssetEditor.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "ComboSystemGraph.h"
#include "ComboSystemGraphEdge.h"
#include "ComboSystemGraphNodeFactory.h"
#include "SGraphPanel.h"
#include "ComboSystemGraphEntryNode.h"
#include "ComboSystemGraphJumpNode.h"
#include "ComboSystemGraphSchema.h"
#include "SComboFlowPreview.h"
#include "../SkillEditor/SWcSkillViewport.h"
#include "Animation/AnimMontage.h"
#include "Engine/Blueprint.h"
#include "GameAnimationSample/GAS/WcGameplayAbility.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Widgets/Docking/SDockTab.h"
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
	{
		// 首次打开时两个端点都未绘制，卡片旧位置也在视口外。
		auto Panel = SNew(SGraphPanel).GraphObj(Page);
		auto From = SNew(SComboSystemGraphNode, B);
		auto To = SNew(SComboSystemGraphNode, Jump);
		auto Card = SNew(SComboSystemGraphNode, Edge);
		Panel->AddGraphNode(From);
		Panel->AddGraphNode(To);
		Panel->AddGraphNode(Card);
		From->SlatePrepass();
		To->SlatePrepass();
		Card->SlatePrepass();
		TestFalse(TEXT("Transition gets layout before clipping"), Card->ShouldAllowCulling());
		TestFalse(TEXT("Connected endpoints preserve real pins"), From->ShouldAllowCulling() || To->ShouldAllowCulling());
		Edge->NodePosX = -10000;
		Card->PerformSecondPassLayout({});
		const int32 X = Edge->NodePosX;
		TestTrue(TEXT("Unpainted transition between endpoints"), X > B->NodePosX && X < Jump->NodePosX);
		B->NodePosX += 2000;
		Jump->NodePosX += 2000;
		Card->PerformSecondPassLayout({});
		TestEqual(TEXT("Offscreen transition follows endpoints"), Edge->NodePosX, X + 2000);
		B->NodePosX -= 2000;
		Jump->NodePosX -= 2000;
		Card->PerformSecondPassLayout({});
		TestEqual(TEXT("Transition returns to original position"), Edge->NodePosX, X);
	}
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
	Ed->OnNodeDoubleClicked(Entry);
	Ed->OnNodeDoubleClicked(Jump);
	TestTrue(TEXT("Structural nodes do not open skills"), Ed->SkillTabs.IsEmpty());
	auto* Skill = FKismetEditorUtilities::CreateBlueprint(UWcGameplayAbility::StaticClass(), GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("DockTestSkill")), BPTYPE_Normal);
	if (!TestNotNull(TEXT("Test skill"), Skill)) return false;
	B->NodeData.AbilityClass = Skill->GeneratedClass.Get();
	Ed->OnNodeDoubleClicked(B);
	const auto GraphTab = Ed->GetTabManager()->FindExistingLiveTab(Ed->GraphTabId);
	const auto SkillTab = Ed->SkillTabs.FindRef(Skill).Pin();
	if (!TestTrue(TEXT("Both tabs exist"), GraphTab && SkillTab)) return false;
	TestTrue(TEXT("Skill docks with graph"), GraphTab->GetParentDockTabStack().IsValid()
		&& GraphTab->GetParentDockTabStack() == SkillTab->GetParentDockTabStack());
	GraphTab->ActivateInParent(ETabActivationCause::SetDirectly);
	A->NodeData.AbilityClass = B->NodeData.AbilityClass;
	auto* Montage = LoadObject<UAnimMontage>(nullptr,
		TEXT("/Game/Grruzam_Fighter_Pack/Animations/Fighter/2_Attacks/1__3Combos/Root/Anim_Fighter_Attack_3combo_1_Root_Montage.Anim_Fighter_Attack_3combo_1_Root_Montage"));
	if (!TestNotNull(TEXT("Combo preview montage"), Montage)) return false;
	Skill->GeneratedClass->GetDefaultObject<UWcGameplayAbility>()->PreviewMontage = Montage;
	Ed->PreviewSelection(B);
	auto Preview = Ed->ComboPreview;
	if (!TestTrue(TEXT("Select to preview"), Preview && Preview->Current.Get() == B && Preview->View->CanPlay())) return false;
	TestTrue(TEXT("Resolve cross-page transition"), Preview->Branches.Num() == 1 && Preview->Branches[0].Target.Get() == A);
	Preview->OpenTransition();
	if (!TestNotNull(TEXT("Preview chosen edge"), Preview->View->GetTransition())) return false;
	Preview->EditTiming(0.1f, 0.05f);
	Preview->View->EndTransition();
	Preview->OpenTransition();
	if (!TestNotNull(TEXT("Reopen chosen edge"), Preview->View->GetTransition())) return false;
	TestEqual(TEXT("Remember cut per edge"), Preview->View->GetTransition()->Cut, 0.1f);
	TestEqual(TEXT("Remember blend per edge"), Preview->View->GetTransition()->Blend, 0.05f);
	Preview->View->EndTransition();
	Preview->bChain = true;
	Preview->View->ScrubTo(Preview->View->Duration());
	Preview->OnFinished();
	TestTrue(TEXT("Same ability restarts on next node"), Preview->Current.Get() == A && Preview->View->GetPosition() == 0.f && Preview->View->IsPlaying());
	TestTrue(TEXT("Follow preview across pages"), Ed->ActiveGraph == Main && Main->PreviewNode.Get() == A && Page->PreviewEdge.Get() == Edge);
	Preview->Start(B);
	Preview->View->ScrubTo(0.1f);
	Preview->Visited.Add(A->NodeGuid);
	Preview->Advance(false);
	TestTrue(TEXT("Auto preview stops before revisiting node"), Preview->Current.Get() == B);
	Preview->Advance(true);
	TestTrue(TEXT("Manual cut to next node"), Preview->Current.Get() == A);
	Preview->Reset();
	TestTrue(TEXT("Preview releases highlights"), !Main->PreviewNode.IsValid() && !Page->PreviewEdge.IsValid());
	Ed->OnNodeDoubleClicked(A);
	TestTrue(TEXT("Shared skill refocuses same tab"), SkillTab->IsForeground() && Ed->SkillTabs.FindRef(Skill).Pin() == SkillTab);
	SkillTab->RequestCloseTab();
	TestTrue(TEXT("Closed tab removed"), Ed->SkillTabs.IsEmpty());
	Ed->OnNodeDoubleClicked(B);
	TestTrue(TEXT("Reopen creates new tab"), Ed->SkillTabs.FindRef(Skill).IsValid() && Ed->SkillTabs.FindRef(Skill).Pin() != SkillTab);
	return true;
}
#endif
