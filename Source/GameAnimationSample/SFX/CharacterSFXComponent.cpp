#include "CharacterSFXComponent.h"

#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "Sound/SoundBase.h"

UCharacterSFXComponent::UCharacterSFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UAudioComponent* UCharacterSFXComponent::PlayAttachedSound(USoundBase* Sound, const FTransform& RelativeTransform,
	FName SoundId, FName SocketName, float Duration, float VolumeMultiplier, float PitchMultiplier)
{
	USceneComponent* Parent = AWcCharacter::FindEffectAttachParent(GetOwner(), SocketName);
	if (!Parent) return nullptr;
	return StartSound(Sound, RelativeTransform, Parent, SocketName, SoundId, Duration, VolumeMultiplier, PitchMultiplier);
}

UAudioComponent* UCharacterSFXComponent::PlaySoundAtLocation(USoundBase* Sound, const FTransform& WorldTransform,
	FName SoundId, float Duration, float VolumeMultiplier, float PitchMultiplier)
{
	return StartSound(Sound, WorldTransform, nullptr, NAME_None, SoundId, Duration, VolumeMultiplier, PitchMultiplier);
}

UAudioComponent* UCharacterSFXComponent::StartSound(USoundBase* Sound, const FTransform& Transform, USceneComponent* Parent,
	FName SocketName, FName SoundId, float Duration, float VolumeMultiplier, float PitchMultiplier)
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!IsValid(Sound) || !IsValid(Owner) || !World || !World->bAllowAudioPlayback || World->IsNetMode(NM_DedicatedServer)
		|| !FMath::IsFinite(Duration) || !FMath::IsFinite(VolumeMultiplier) || VolumeMultiplier < 0.f
		|| !FMath::IsFinite(PitchMultiplier) || PitchMultiplier <= 0.f)
	{
		return nullptr;
	}

	// Defer playback until the attachment, completion delegate and ID replacement are ready.
	FAudioDevice::FCreateComponentParams Params(World, Owner);
	Params.SetLocation(Parent ? Parent->GetSocketTransform(SocketName).TransformPosition(Transform.GetLocation())
		: Transform.GetLocation());
	UAudioComponent* Instance = FAudioDevice::CreateComponent(Sound, Params);
	if (!Instance) return nullptr;

	if (Parent)
	{
		if (!Instance->AttachToComponent(Parent, FAttachmentTransformRules::KeepRelativeTransform, SocketName))
		{
			Instance->DestroyComponent();
			return nullptr;
		}
		Instance->SetRelativeLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
	}
	else
	{
		Instance->SetWorldLocationAndRotation(Transform.GetLocation(), Transform.GetRotation());
	}
	Instance->bAutoDestroy = true;
	Instance->bAllowSpatialization = Params.ShouldUseAttenuation();
	Instance->SubtitlePriority = Sound->GetSubtitlePriority();
	Instance->SetVolumeMultiplier(VolumeMultiplier);
	Instance->SetPitchMultiplier(PitchMultiplier);

	for (int32 Index = ActiveSounds.Num() - 1; Index >= 0; --Index)
	{
		const FActiveSoundEntry& Entry = ActiveSounds[Index];
		if (!Entry.Instance.IsValid() || (!SoundId.IsNone() && Entry.Id == SoundId))
		{
			StopAt(Index);
		}
	}

	ActiveSounds.Add({SoundId, Instance});
	Instance->OnAudioFinishedNative.AddUObject(this, &UCharacterSFXComponent::OnSoundFinished);
	Instance->Play();
	if (!IsValid(Instance) || !Instance->IsPlaying())
	{
		OnSoundFinished(Instance);
		if (IsValid(Instance)) Instance->DestroyComponent();
		return nullptr;
	}
	// The audio device schedules this on the instance, so replacing an ID cannot inherit its timeout.
	if (Duration > 0.f) Instance->StopDelayed(Duration);
	return Instance;
}

UAudioComponent* UCharacterSFXComponent::FindSound(FName SoundId) const
{
	if (SoundId.IsNone()) return nullptr;
	for (const FActiveSoundEntry& Entry : ActiveSounds)
	{
		if (Entry.Id == SoundId)
		{
			UAudioComponent* Instance = Entry.Instance.Get();
			return Instance && Instance->IsPlaying() ? Instance : nullptr;
		}
	}
	return nullptr;
}

bool UCharacterSFXComponent::StopSound(FName SoundId)
{
	return StopSoundInstance(FindSound(SoundId));
}

bool UCharacterSFXComponent::StopSoundInstance(UAudioComponent* Instance)
{
	if (!IsValid(Instance)) return false;
	const int32 Index = ActiveSounds.IndexOfByPredicate([Instance](const FActiveSoundEntry& Entry)
	{
		return Entry.Instance.Get() == Instance;
	});
	if (Index == INDEX_NONE) return false;
	StopAt(Index);
	return true;
}

void UCharacterSFXComponent::StopAt(int32 Index)
{
	UAudioComponent* Instance = ActiveSounds[Index].Instance.Get();
	ActiveSounds.RemoveAtSwap(Index);
	if (Instance)
	{
		Instance->OnAudioFinishedNative.RemoveAll(this);
		Instance->Stop();
	}
}

void UCharacterSFXComponent::OnSoundFinished(UAudioComponent* Instance)
{
	// UAudioComponent destroys itself after this notification.
	ActiveSounds.RemoveAllSwap([Instance](const FActiveSoundEntry& Entry)
	{
		return !Entry.Instance.IsValid() || Entry.Instance.Get() == Instance;
	});
}

void UCharacterSFXComponent::StopAllSounds()
{
	while (!ActiveSounds.IsEmpty())
	{
		StopAt(ActiveSounds.Num() - 1);
	}
}

void UCharacterSFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopAllSounds();
	Super::EndPlay(EndPlayReason);
}
