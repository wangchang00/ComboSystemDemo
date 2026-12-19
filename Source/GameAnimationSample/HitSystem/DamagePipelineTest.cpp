#include "DamageShapeComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AnimNotifyState_ShapeTrace.h"
#include "Animation/AnimNotifyQueue.h"
#include "Components/SkeletalMeshComponent.h"
#include "DamageCalculateComponent.h"
#include "DamageHitProcessComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#if WITH_EDITOR
#include "SceneManagement.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDamagePipelineTest, "GameAnimationSample.HitSystem.Pipeline",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDamagePipelineTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("World"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };

	auto* Source = World->SpawnActor<AWcPlayerCharacter>();
	auto* Target = World->SpawnActor<AWcCharacter>(FVector(300, 0, 0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Source"), Source) || !TestNotNull(TEXT("Target"), Target)) return false;
	Target->ASCComponent->InitAbilityActorInfo(Target, Target);
	Target->ASCComponent->AddAttributeSetSubobject(Target->AttributeSet);
	auto* Notify = NewObject<UAnimNotifyState_ShapeTrace>();
	auto* Mesh = Source->GetMesh();
	Mesh->SetWorldTransform(FTransform(FVector(100, 0, 0)));
	FAnimNotifyEventReference First, Second;
	First.SetNotifyInstanceID(1);
	Second.SetNotifyInstanceID(2);
	Notify->Shapes.AddDefaulted_GetRef().Shape = EDamageTraceShape::Box;
	Notify->Shapes.AddDefaulted_GetRef().Shape = EDamageTraceShape::Capsule;
	Notify->BaseDamage = 40.f;
#if WITH_EDITOR
	// Capture the wire primitives submitted by Persona without requiring a GPU.
	struct FPreviewLines : FSimpleElementCollector
	{
		TArray<FLinearColor> Colors;
		virtual void DrawTranslucentLine(const FVector&, const FVector&, const FLinearColor& Color, uint8, float, float, bool) override
		{
			Colors.AddUnique(Color);
		}
		virtual void DrawLine(const FVector&, const FVector&, const FLinearColor& Color, uint8, float, float, bool) override
		{
			Colors.AddUnique(Color);
		}
	};
	FPreviewLines Preview;
	FAnimNotifyEvent Event;
	Event.NotifyStateClass = Notify;
	Event.SetTime(0.2f);
	Event.SetDuration(0.5f);
	Notify->Shapes[0].Color = FLinearColor::Red;
	Notify->Shapes[1].Color = FLinearColor::Green;
	Notify->Shapes[2].Color = FLinearColor::Blue;
	Notify->DrawPreviewAtTime(&Preview, Mesh, Event, 0.1f);
	Notify->DrawPreviewAtTime(&Preview, Mesh, Event, 0.8f);
	TestEqual(TEXT("No preview outside notify"), Preview.Colors.Num(), 0);
	Notify->DrawPreviewAtTime(&Preview, Mesh, Event, 0.4f);
	TestEqual(TEXT("Sphere, box and capsule submit lines inside notify"), Preview.Colors.Num(), 3);
#endif
	auto Health = [Target]() { return Target->AttributeSet->GetHealth(); };
	Target->DamageHitProcessComponent->bBlocking = true;
	Target->DamageCaculateComponent->Armor = 2.f;
	Notify->NotifyBegin(Mesh, nullptr, 1.f, First);
	TestEqual(TEXT("Out of range"), Health(), 100.f);
	Mesh->SetWorldLocation(FVector(500, 0, 0));
	Notify->NotifyTick(Mesh, nullptr, 0.016f, First);
	TestEqual(TEXT("Sweep applies block before armor"), Health(), 92.f);
	Mesh->SetWorldLocation(Target->GetActorLocation());
	Notify->NotifyTick(Mesh, nullptr, 0.016f, First);
	TestEqual(TEXT("One hit per attack"), Health(), 92.f);
	Notify->NotifyBegin(Mesh, nullptr, 1.f, Second);
	TestEqual(TEXT("Overlapping playback has independent hit history"), Health(), 84.f);
	Notify->NotifyEnd(Mesh, nullptr, Second);
	Notify->NotifyTick(Mesh, nullptr, 0.016f, First);
	TestEqual(TEXT("First playback retains history"), Health(), 84.f);
	Notify->NotifyEnd(Mesh, nullptr, First);

	Target->DamageHitProcessComponent->bBlocking = false;
	Target->DamageHitProcessComponent->bInvulnerable = true;
	Notify->BaseDamage = 20.f;
	Notify->NotifyBegin(Mesh, nullptr, 1.f, First);
	TestEqual(TEXT("Invulnerable"), Health(), 84.f);
	Notify->NotifyEnd(Mesh, nullptr, First);
	Target->DamageHitProcessComponent->bInvulnerable = false;
	Mesh->SetWorldLocation(FVector(100, 0, 0));
	Notify->Shapes[1].LocalTransform.SetTranslation(FVector(200, 0, 0));
	Notify->NotifyTick(Mesh, nullptr, 0.016f, First);
	TestEqual(TEXT("Ended window does not trace"), Health(), 84.f);
	Notify->NotifyBegin(Mesh, nullptr, 1.f, First);
	TestEqual(TEXT("Only offset box overlaps"), Health(), 66.f);
	Notify->NotifyEnd(Mesh, nullptr, First);
	Notify->Shapes[1].SocketName = TEXT("MissingSocket");
	Notify->Shapes[2].LocalTransform.SetTranslation(FVector(200, 0, 0));
	Notify->BaseDamage = 200.f;
	Notify->NotifyBegin(Mesh, nullptr, 1.f, First);
	Notify->NotifyEnd(Mesh, nullptr, First);
	TestEqual(TEXT("Health floor"), Health(), 0.f);
	return true;
}
#endif
