#include "BackForceComponent.h"

#include "Components/SceneComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"

namespace
{
	bool CanApplyBackForce(AActor* Target)
	{
		if (!IsValid(Target) || Target->IsActorBeingDestroyed())
		{
			return false;
		}
		const USceneComponent* Root = Target->GetRootComponent();
		return IsValid(Root) && Root->IsRegistered() && Root->Mobility == EComponentMobility::Movable
			&& !Root->IsSimulatingPhysics();
	}

	float EvaluateSpring(float T, float Damping)
	{
		// Unit step response from rest. Fit eight decay time constants into Duration.
		const float Decay = 8.f * T;
		const float Phase = Decay * FMath::Sqrt(1.f - Damping * Damping) / Damping;
		// sin(phase) / phase tends to 1 at critical damping.
		const float Sinc = Phase < UE_SMALL_NUMBER ? 1.f : FMath::Sin(Phase) / Phase;
		const float Error = FMath::Exp(-Decay) * (FMath::Cos(Phase) + Decay * Sinc);
		// Fade the remaining error to zero with zero end velocity.
		return 1.f - Error * (1.f - FMath::SmoothStep(0.8f, 1.f, T));
	}

	float EvaluateBackForce(EBackForceTransition Transition, float T, float Damping)
	{
		switch (Transition)
		{
		case EBackForceTransition::EaseIn: return T * T;
		case EBackForceTransition::EaseOut: return T * (2.f - T);
		case EBackForceTransition::EaseInOut: return T * T * (3.f - 2.f * T);
		case EBackForceTransition::Spring: return EvaluateSpring(T, Damping);
		default: return T;
		}
	}
}

UBackForceComponent::UBackForceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UBackForceComponent::StartBackForce(const FBackForceConfig& Config)
{
	AActor* Target = GetOwner();
	if (!IsRegistered() || !CanApplyBackForce(Target) || !FMath::IsFinite(Config.Distance) || Config.Distance <= 0.f
		|| !FMath::IsFinite(Config.Duration) || Config.Duration < 0.f || Config.Direction.ContainsNaN())
	{
		return false;
	}
	const FVector Direction = Config.Direction.GetSafeNormal();
	if (Direction.IsZero())
	{
		return false;
	}

	const FVector Displacement = Direction * Config.Distance;
	const float Damping = FMath::IsFinite(Config.SpringDampingRatio)
		? FMath::Clamp(Config.SpringDampingRatio, 0.4f, 1.f) : 1.f;
#if WITH_EDITOR
	DebugLastForce.Emplace(Config, Direction);
	DebugLastForce->SpringDampingRatio = Damping;
#endif
	if (Config.Duration == 0.f)
	{
		Target->AddActorWorldOffset(Displacement, true);
		return true;
	}

	ActiveTasks.Add(FBackForceTask{Displacement, Config.Duration, Config.Transition, Damping});
	SetComponentTickEnabled(true);
	return true;
}

FVector UBackForceComponent::FBackForceTask::Advance(float DeltaTime)
{
	Elapsed = FMath::Min(Elapsed + DeltaTime, Duration);
	const float Next = EvaluateBackForce(Transition, Elapsed / Duration, SpringDampingRatio);
	Step = Next - Progress;
	Progress = Next;
	return Displacement * Step;
}

void UBackForceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Target = GetOwner();
	if (!CanApplyBackForce(Target))
	{
		ActiveTasks.Reset();
		SetComponentTickEnabled(false);
		return;
	}

	FVector Delta = FVector::ZeroVector;
	for (int32 Index = ActiveTasks.Num() - 1; Index >= 0; --Index)
	{
		FBackForceTask& Task = ActiveTasks[Index];
		Delta += Task.Advance(DeltaTime);
		if (Task.Elapsed >= Task.Duration)
		{
			ActiveTasks.RemoveAtSwap(Index, 1, EAllowShrinking::No);
		}
	}

	if (!Delta.IsNearlyZero())
	{
		// Overlap callbacks may append tasks that did not contribute to this sweep.
		const int32 MovingCount = ActiveTasks.Num();
		FHitResult Hit;
		Target->AddActorWorldOffset(Delta, true, &Hit);
		if (!IsValid(this))
		{
			return;
		}
		if (Hit.bBlockingHit)
		{
			for (int32 Index = MovingCount - 1; Index >= 0; --Index)
			{
				// An underdamped spring can move against its original direction.
				const FBackForceTask& Task = ActiveTasks[Index];
				if (Task.Step * FVector::DotProduct(Task.Displacement, Hit.Normal) < 0.)
				{
					ActiveTasks.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				}
			}
		}
	}
	if (ActiveTasks.IsEmpty())
	{
		SetComponentTickEnabled(false);
	}
}
