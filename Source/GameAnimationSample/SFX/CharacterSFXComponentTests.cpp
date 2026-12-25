#include "CharacterSFXComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Data/TableDefine.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Sound/SoundWaveProcedural.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCharacterSFXTest, "GameAnimationSample.SFX.CharacterPlayback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCharacterSFXTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AWcCharacter* Character = World->SpawnActor<AWcCharacter>();
	if (!TestNotNull(TEXT("Character"), Character)) return false;

	UCharacterSFXComponent* SFX = Character->SFXComponent;
	if (!TestNotNull(TEXT("Character owns SFX component"), SFX)) return false;
	ON_SCOPE_EXIT { SFX->StopAllSounds(); };
	const FName Id(TEXT("TestSound"));
	const FTransform Offset(FVector(10, 20, 30));
	TestNull(TEXT("No asset"), SFX->PlayAttachedSound(nullptr, Offset, Id));
	TestFalse(TEXT("Unknown ID"), SFX->StopSound(Id));
	if (!GEngine->UseSound() || !World->GetAudioDeviceRaw())
	{
		AddWarning(TEXT("No audio device available for playback checks"));
		return true;
	}

	// Separate silent streams allow overlapping playback without a content dependency.
	auto MakeSound = []()
	{
		USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
		Wave->SetSampleRate(24000);
		Wave->NumChannels = 1;
		Wave->Duration = INDEFINITELY_LOOPING_DURATION;
		return Wave;
	};

	UAudioComponent* First = SFX->PlayAttachedSound(MakeSound(), Offset, Id, NAME_None, 2.f, 0.5f, 1.25f);
	if (!TestNotNull(TEXT("Attached playback"), First)) return false;
	TestTrue(TEXT("Attached to driver"), First->GetAttachParent() == Character->GetMesh());
	TestTrue(TEXT("Relative offset"), First->GetRelativeLocation().Equals(Offset.GetLocation()));
	TestEqual(TEXT("Volume"), First->VolumeMultiplier, 0.5f);
	TestEqual(TEXT("Pitch"), First->PitchMultiplier, 1.25f);
	TestNull(TEXT("Missing socket"), SFX->PlayAttachedSound(MakeSound(), Offset, Id, TEXT("NotASocket")));
	TestTrue(TEXT("Failed request preserves active sound"), SFX->FindSound(Id) == First);

	UAudioComponent* Second = SFX->PlaySoundAtLocation(MakeSound(), Offset, Id);
	if (!TestNotNull(TEXT("World playback"), Second)) return false;
	TestTrue(TEXT("Old sound stopped"), !IsValid(First) || !First->IsPlaying());
	TestTrue(TEXT("New sound found"), SFX->FindSound(Id) == Second);
	TestNull(TEXT("Fixed location has no parent"), Second->GetAttachParent());
	Character->SetActorLocation(FVector(100, 100, 100));
	TestTrue(TEXT("Fixed location does not follow"), Second->GetComponentLocation().Equals(Offset.GetLocation()));

	Character->DisplayMesh = NewObject<USkeletalMeshComponent>(Character);
	Character->DisplayMesh->RegisterComponent();
	UAudioComponent* A = SFX->PlayAttachedSound(MakeSound(), Offset);
	UAudioComponent* B = SFX->PlayAttachedSound(MakeSound(), Offset);
	if (!TestNotNull(TEXT("First anonymous sound"), A) || !TestNotNull(TEXT("Second anonymous sound"), B)) return false;
	TestTrue(TEXT("Display mesh preferred"), A->GetAttachParent() == Character->DisplayMesh);
	TestTrue(TEXT("Anonymous sounds overlap"), A != B && A->IsPlaying() && B->IsPlaying());
	TestTrue(TEXT("Stop by instance"), SFX->StopSoundInstance(A));
	TestFalse(TEXT("Instance removed"), SFX->StopSoundInstance(A));
	TestTrue(TEXT("Stop by ID"), SFX->StopSound(Id));
	TestNull(TEXT("ID removed"), SFX->FindSound(Id));
	TestTrue(TEXT("Other sound unaffected"), B->IsPlaying());
	SFX->StopAllSounds();
	TestTrue(TEXT("All stopped"), !IsValid(B) || !B->IsPlaying());

	FHitEffectTableRow Row;
	Row.HitSFXs.AddDefaulted();
	TestFalse(TEXT("Empty hit sound skipped"), Row.HasHitEffects());
	FHitSFXEntry& Layer = Row.HitSFXs.AddDefaulted_GetRef();
	Layer.Sound = MakeSound();
	Layer.Duration = 0.5f;
	Layer.RelativeTransform.SetTranslation(FVector(5, 0, 0));
	Layer.VolumeMultiplier = 0.6f;
	Layer.PitchMultiplier = 1.2f;
	FHitSFXEntry& Other = Row.HitSFXs.AddDefaulted_GetRef();
	Other.Sound = MakeSound();
	Other.Duration = 0.2f;
	TestTrue(TEXT("Sound alone triggers presentation"), Row.HasHitEffects());
	const FTransform Impact(FRotator(0, 90, 0), FVector(10, 20, 30));
	Character->DamageHitProcessComponent->PlayHitEffects(Row, Impact);
	TInlineComponentArray<UAudioComponent*> Audio(Character);
	Audio.RemoveAll([](const UAudioComponent* Component) { return !Component->IsPlaying(); });
	TestEqual(TEXT("Both valid sound layers play"), Audio.Num(), 2);
	auto* Match = Audio.FindByPredicate([&](const UAudioComponent* Component)
	{
		return Component->Sound == Row.HitSFXs[1].Sound;
	});
	if (!TestNotNull(TEXT("First hit layer"), Match)) return false;
	TestTrue(TEXT("Offset follows impact normal"), (*Match)->GetComponentLocation().Equals(FVector(10, 25, 30)));
	TestEqual(TEXT("Hit volume"), (*Match)->VolumeMultiplier, 0.6f);
	TestEqual(TEXT("Hit pitch"), (*Match)->PitchMultiplier, 1.2f);
	return true;
}

#endif
