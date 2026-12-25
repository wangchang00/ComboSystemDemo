#include "CharacterVFXComponent.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

UCharacterVFXComponent::UCharacterVFXComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UNiagaraComponent* UCharacterVFXComponent::PlayAttachedEffect(UNiagaraSystem* System,
	const FTransform& RelativeTransform, FName EffectId, FName SocketName, float Duration)
{
	AActor* Owner = GetOwner();
	if (!IsValid(System) || !IsValid(Owner) || !GetWorld() || Owner->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	USceneComponent* Parent = AWcCharacter::FindEffectAttachParent(Owner, SocketName);
	if (!Parent)
	{
		return nullptr;
	}

	// Register completion before activation, including systems that finish synchronously.
	UNiagaraComponent* Instance = UNiagaraFunctionLibrary::SpawnSystemAttached(System, Parent, SocketName,
		RelativeTransform.GetLocation(), RelativeTransform.Rotator(), RelativeTransform.GetScale3D(),
		EAttachLocation::KeepRelativeOffset, true, ENCPoolMethod::None, false, false);
	return StartEffect(Instance, EffectId, Duration);
}

UNiagaraComponent* UCharacterVFXComponent::PlayEffectAtLocation(UNiagaraSystem* System,
	const FTransform& WorldTransform, FName EffectId, float Duration)
{
	if (!IsValid(System) || !IsValid(GetOwner()) || !GetWorld() || GetOwner()->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	UNiagaraComponent* Instance = UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, System,
		WorldTransform.GetLocation(), WorldTransform.Rotator(), WorldTransform.GetScale3D(), true, false);
	return StartEffect(Instance, EffectId, Duration);
}

UNiagaraComponent* UCharacterVFXComponent::StartEffect(UNiagaraComponent* Instance, FName EffectId, float Duration)
{
	if (!IsValid(Instance))
	{
		return nullptr;
	}

	for (int32 Index = ActiveEffects.Num() - 1; Index >= 0; --Index)
	{
		const FActiveEffect& Effect = ActiveEffects[Index];
		if (!Effect.Instance.IsValid() || (!EffectId.IsNone() && Effect.Id == EffectId))
		{
			RemoveEffectAt(Index, true);
		}
	}

	FActiveEffect& Effect = ActiveEffects.AddDefaulted_GetRef();
	Effect.Id = EffectId;
	Effect.Instance = Instance;
	Instance->OnSystemFinished.AddDynamic(this, &UCharacterVFXComponent::OnEffectFinished);
	if (Duration > 0.f)
	{
		// Bind to the instance so an old timeout cannot stop a replacement.
		GetWorld()->GetTimerManager().SetTimer(Effect.Timer,
			FTimerDelegate::CreateWeakLambda(this, [this, WeakInstance = Effect.Instance]()
			{
				StopEffectInstance(WeakInstance.Get());
			}), Duration, false);
	}

	Instance->Activate(true);
	return IsValid(Instance) ? Instance : nullptr;
}

UNiagaraComponent* UCharacterVFXComponent::FindEffect(FName EffectId) const
{
	if (!EffectId.IsNone())
	{
		for (const FActiveEffect& Effect : ActiveEffects)
		{
			if (Effect.Id == EffectId)
			{
				return Effect.Instance.Get();
			}
		}
	}
	return nullptr;
}

bool UCharacterVFXComponent::StopEffect(FName EffectId)
{
	return StopEffectInstance(FindEffect(EffectId));
}

bool UCharacterVFXComponent::StopEffectInstance(UNiagaraComponent* Instance)
{
	if (Instance)
	{
		for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
		{
			if (ActiveEffects[Index].Instance.Get() == Instance)
			{
				RemoveEffectAt(Index, true);
				return true;
			}
		}
	}
	return false;
}

void UCharacterVFXComponent::OnEffectFinished(UNiagaraComponent* Instance)
{
	for (int32 Index = 0; Index < ActiveEffects.Num(); ++Index)
	{
		if (ActiveEffects[Index].Instance.Get() == Instance)
		{
			// Niagara auto-destroys the component after this callback.
			RemoveEffectAt(Index, false);
			return;
		}
	}
}

void UCharacterVFXComponent::RemoveEffectAt(int32 Index, bool bDestroy)
{
	FActiveEffect Effect = ActiveEffects[Index];
	ActiveEffects.RemoveAtSwap(Index);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(Effect.Timer);
	}
	if (UNiagaraComponent* Instance = Effect.Instance.Get())
	{
		Instance->OnSystemFinished.RemoveDynamic(this, &UCharacterVFXComponent::OnEffectFinished);
		if (bDestroy)
		{
			Instance->DestroyComponent();
		}
	}
}

void UCharacterVFXComponent::StopAllEffects()
{
	while (!ActiveEffects.IsEmpty())
	{
		RemoveEffectAt(ActiveEffects.Num() - 1, true);
	}
}

void UCharacterVFXComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopAllEffects();
	Super::EndPlay(EndPlayReason);
}
