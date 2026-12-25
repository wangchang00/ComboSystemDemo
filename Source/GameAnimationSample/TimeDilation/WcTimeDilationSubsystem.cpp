#include "WcTimeDilationSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"

bool UWcTimeDilationSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UWcTimeDilationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UWcTimeDilationSubsystem, STATGROUP_Tickables);
}

FWcTimeDilationHandle UWcTimeDilationSubsystem::RequestTimeDilation(
	UObject* Source, const FWcTimeDilationRequest& Request, AActor* Target)
{
	UWorld* World = GetWorld();
	const bool bWorld = Request.Scope == EWcTimeDilationScope::World;
	if (!IsInitialized() || !World || World->bIsTearingDown || !IsValid(Source)
		|| (Source->GetWorld() && Source->GetWorld() != World)
		|| (bWorld ? Target != nullptr : !IsValid(Target) || Target->GetWorld() != World)
		|| !FMath::IsFinite(Request.TimeScale) || Request.TimeScale < 0.01f || Request.TimeScale > 1.f
		|| !FMath::IsFinite(Request.Duration) || Request.Duration < 0.f
		|| !FMath::IsFinite(Request.BlendInTime) || Request.BlendInTime < 0.f
		|| !FMath::IsFinite(Request.BlendOutTime) || Request.BlendOutTime < 0.f
		|| (!Request.bUntilReleased && Request.Duration == 0 && Request.BlendInTime == 0 && Request.BlendOutTime == 0))
	{
		return {};
	}

	FWcTimeDilationTrack* Track = Tracks.FindByPredicate([=](const FWcTimeDilationTrack& Item)
	{
		return Item.bWorld == bWorld && Item.Target.Get() == Target;
	});
	if (!Track)
	{
		Track = &Tracks.AddDefaulted_GetRef();
		Track->bWorld = bWorld;
		Track->Target = Target;
		Track->Baseline = Track->LastApplied = bWorld ? World->GetWorldSettings()->TimeDilation : Target->CustomTimeDilation;
	}

	const double Now = World->GetAudioTimeSeconds();
	const FWcTimeDilationHandle Handle = Track->Add(Source, Request, Now);
	Apply(Now);
	return Handle;
}

void UWcTimeDilationSubsystem::ReleaseTimeDilation(FWcTimeDilationHandle Handle, bool bImmediate)
{
	const double Now = GetWorld()->GetAudioTimeSeconds();
	for (FWcTimeDilationTrack& Track : Tracks)
	{
		if (FWcTimeDilationEntry* Entry = Track.Entries.FindByPredicate([&](const FWcTimeDilationEntry& Item) { return Item.Handle.Id == Handle.Id; }))
		{
			Entry->Release(Now, bImmediate);
			break;
		}
	}
	Apply(Now);
}

void UWcTimeDilationSubsystem::ReleaseAllForSource(UObject* Source, bool bImmediate)
{
	if (!Source) return;
	const double Now = GetWorld()->GetAudioTimeSeconds();
	for (FWcTimeDilationTrack& Track : Tracks)
	{
		for (FWcTimeDilationEntry& Entry : Track.Entries)
		{
			if (Entry.Source.Get() == Source) Entry.Release(Now, bImmediate);
		}
	}
	Apply(Now);
}

bool UWcTimeDilationSubsystem::IsTimeDilationActive(FWcTimeDilationHandle Handle) const
{
	const double Now = GetWorld()->GetAudioTimeSeconds();
	for (const FWcTimeDilationTrack& Track : Tracks)
	{
		if (!Track.bWorld && !Track.Target.IsValid()) continue;
		for (const FWcTimeDilationEntry& Entry : Track.Entries)
		{
			if (Entry.Handle.Id == Handle.Id) return Entry.Source.IsValid() && !Entry.Expired(Now);
		}
	}
	return false;
}

void UWcTimeDilationSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// World audio time pauses with the game but is unaffected by time dilation.
	if (!Tracks.IsEmpty()) Apply(GetWorld()->GetAudioTimeSeconds());
}

void UWcTimeDilationSubsystem::Apply(double Now, bool bClear)
{
	if (Tracks.IsEmpty()) return;
	AWorldSettings* Settings = GetWorld()->GetWorldSettings();
	Tracks.RemoveAllSwap([=](FWcTimeDilationTrack& Track)
	{
		AActor* Target = Track.Target.Get();
		if (Track.bWorld ? !IsValid(Settings) : !Target) return true;
		if (bClear) Track.Entries.Reset();
		else Track.Entries.RemoveAll([Now](const FWcTimeDilationEntry& Entry)
		{
			return !Entry.Source.IsValid() || Entry.Expired(Now);
		});

		// Preserve external changes as a new baseline, including on the final release.
		const float Current = Track.bWorld ? Settings->TimeDilation : Target->CustomTimeDilation;
		if (Current != Track.LastApplied) Track.Baseline = Current;
		const float Desired = Track.Baseline * Track.Resolve(Now);
		Track.LastApplied = Current;
		if (Current != Desired)
		{
			if (Track.bWorld) Track.LastApplied = Settings->SetTimeDilation(Desired);
			else Track.LastApplied = Target->CustomTimeDilation = Desired;
		}
		return Track.Entries.IsEmpty();
	});
}

void UWcTimeDilationSubsystem::OnWorldEndPlay(UWorld& InWorld)
{
	Apply(0, true);
	Super::OnWorldEndPlay(InWorld);
}

void UWcTimeDilationSubsystem::Deinitialize()
{
	Apply(0, true);
	Super::Deinitialize();
}
