#include "HitTimeDilation.h"

#include "GameAnimationSample/TimeDilation/WcTimeDilationSubsystem.h"
#include "GameFramework/Actor.h"

void FHitTimeDilationEntry::Apply(UWcTimeDilationSubsystem& System, AActor* Attacker, AActor* Victim) const
{
	if (!IsValid(Victim)) return;

	FWcTimeDilationRequest Request;
	Request.TimeScale = TimeScale;
	Request.Priority = Priority;
	Request.BlendInTime = BlendInTime;
	Request.Duration = Duration;
	Request.BlendOutTime = BlendOutTime;
	Request.StackPolicy = StackPolicy;

	// Keep one source across a multi-target hit. Environmental hits may have no attacker.
	AActor* Source = IsValid(Attacker) ? Attacker : Victim;
	if (Target == EHitTimeDilationTarget::World)
	{
		System.RequestTimeDilation(Source, Request);
		return;
	}

	Request.Scope = EWcTimeDilationScope::Actor;
	if ((Target == EHitTimeDilationTarget::Attacker || Target == EHitTimeDilationTarget::Both) && IsValid(Attacker))
	{
		System.RequestTimeDilation(Source, Request, Attacker);
	}
	if (Target == EHitTimeDilationTarget::Victim || Target == EHitTimeDilationTarget::Both)
	{
		System.RequestTimeDilation(Source, Request, Victim);
	}
}
