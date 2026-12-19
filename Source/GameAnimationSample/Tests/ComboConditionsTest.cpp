#include "../ComboSystem/Condition/ComboCondition_Attribute.h"
#include "../ComboSystem/Condition/ComboCondition_ComboCount.h"
#include "../ComboSystem/Condition/ComboCondition_ElapsedTime.h"
#include "../ComboSystem/Condition/ComboCondition_GameplayTag.h"
#include "../ComboSystem/Condition/ComboCondition_InputDirection.h"
#include "../ComboSystem/Condition/ComboCondition_IsInAir.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/GAS/WcGameplayAbility.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FComboConditionsTest, "GameAnimationSample.ComboSkill.Conditions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FComboConditionsTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Player = World->SpawnActor<AWcPlayerCharacter>();
	if (!TestNotNull(TEXT("Player"), Player)) return false;
	auto* ASC = Player->GetASCComponent();
	ASC->InitAbilityActorInfo(Player, Player);
	ASC->AddAttributeSetSubobject(Player->AttributeSet);
	auto* Combo = Player->GetComboSystemComponent();
	auto* Asset = NewObject<UComboSystemAsset>();

	auto* Direction = NewObject<UComboCondition_InputDirection>(Asset);
	Direction->Direction = EComboInputDirection::Neutral;
	TestTrue(TEXT("No input"), Direction->CheckCondition(Player));
	Player->SetActorRotation(FRotator(0, 90, 0));
	Player->AddMovementInput(Player->GetActorRightVector(), 1.f, true);
	Player->ConsumeMovementInputVector();
	Direction->Direction = EComboInputDirection::Right;
	TestTrue(TEXT("Direction relative to facing"), Direction->CheckCondition(Player));
	auto* Air = NewObject<UComboCondition_IsInAir>(Asset);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	TestTrue(TEXT("Falling"), Air->CheckCondition(Player));
	Air->bInAir = false;
	TestFalse(TEXT("Not grounded"), Air->CheckCondition(Player));

	auto* Health = NewObject<UComboCondition_Attribute>(Asset);
	TestFalse(TEXT("Unset attribute"), Health->CheckCondition(Player));
	Health->Attribute = UWcAttributeSet::GetHealthAttribute();
	Health->Threshold = Player->AttributeSet->GetHealth();
	TestTrue(TEXT("At exact threshold"), Health->CheckCondition(Player));
	Health->bAtLeast = false;
	TestFalse(TEXT("Strictly below threshold"), Health->CheckCondition(Player));

	const FGameplayTag Input = FGameplayTag::RequestGameplayTag(TEXT("Input.Attack.Main"));
	const FGameplayTag State = FGameplayTag::RequestGameplayTag(TEXT("Abilities.MoveTo"));
	auto* Tags = NewObject<UComboCondition_GameplayTag>(Asset);
	Tags->Query = FGameplayTagQuery::MakeQuery_MatchTag(State);
	Asset->ComboNodes.SetNum(3);
	auto& Root = Asset->ComboNodes[0];
	auto& A = Asset->ComboNodes[1];
	auto& B = Asset->ComboNodes[2];
	Root.NodeName = TEXT("root");
	A.NodeName = TEXT("A");
	B.NodeName = TEXT("B");
	A.AbilityClass = B.AbilityClass = UWcGameplayAbility::StaticClass();
	A.bEnableBlockWindow = B.bEnableBlockWindow = false;
	A.bAllowRootFallback = false;
	auto& Start = Root.Transitions.AddDefaulted_GetRef();
	Start.TargetSlotName = A.NodeName;
	Start.InputTag = Input;
	Start.Conditions = { Tags, Direction };
	Start.ConditionMatch = EComboConditionMatch::Any;
	auto& Local = A.Transitions.AddDefaulted_GetRef();
	Local.TargetSlotName = B.NodeName;
	Local.InputTag = Input;
	Local.Conditions = { Direction, Tags };
	auto* Time = NewObject<UComboCondition_ElapsedTime>(Asset);
	Time->MinSeconds = 0.5f;
	auto* Count = NewObject<UComboCondition_ComboCount>(Asset);
	Count->Minimum = 2;
	auto& Auto = B.Transitions.AddDefaulted_GetRef();
	Auto.Type = EComboTransitionType::Auto;
	Auto.TargetSlotName = A.NodeName;
	Auto.Conditions = { Count, Time };

	Combo->InitRunTimeDataFromAsset(Asset);
	auto Press = [&]() { Combo->ProcessComboSwitchFromInput(FInputActionValue(true), Input, ETriggerEvent::Triggered); };
	Press();
	TestEqual(TEXT("Any condition starts combo"), Combo->GetComboCount(), 1);
	TestFalse(TEXT("All required, no fallback"), Combo->GetCurrentNextTransitionFromInput(Input).IsValidTransition());
	ASC->AddLooseGameplayTag(State);
	Press();
	TestEqual(TEXT("Local input wins once tag matches"), Combo->GetComboCount(), 2);
	Combo->TickComponent(0.25f, LEVELTICK_All, &Combo->PrimaryComponentTick);
	TestEqual(TEXT("Delay not reached"), Combo->GetComboCount(), 2);
	Combo->TickComponent(0.25f, LEVELTICK_All, &Combo->PrimaryComponentTick);
	TestEqual(TEXT("Delayed automatic transition"), Combo->GetComboCount(), 3);
	TestEqual(TEXT("Elapsed time resets"), Combo->GetComboNodeElapsedTime(), 0.f);
	Press();
	Press();
	TestEqual(TEXT("Root fallback restarts the count"), Combo->GetComboCount(), 1);
#if WITH_EDITOR
	const auto& Events = Combo->GetDebugHistory();
	if (TestEqual(TEXT("Includes all successful inputs and auto transition"), Events.Num(), 5))
	{
		TestTrue(TEXT("Auto is traced"), Events[2].Trigger == EComboDebugTrigger::Auto && Events[2].bSucceeded);
		TestTrue(TEXT("Root fallback preserves source and destination"), Events.Last().bRootFallback &&
			Events.Last().Detail.From == B.NodeName && Events.Last().Detail.Target == A.NodeName);
	}
	Combo->InitRunTimeDataFromAsset(Asset);
	TestTrue(TEXT("No stale events after rebuild"), Events.IsEmpty());
#endif
	ASC->CancelAllAbilities();
	return true;
}
#endif
