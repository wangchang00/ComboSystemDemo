#include "WcTimeDilationResolver.h"

void FWcTimeDilationEntry::StartOrRefresh(const FWcTimeDilationRequest& InRequest, double Now)
{
	StartWeight = Handle.Id.IsValid() ? Weight(Now) : 0.f;
	if (!Handle.Id.IsValid())
	{
		Handle.Id = FGuid::NewGuid();
	}
	Request = InRequest;
	Start = Now;
	ReleaseAt = Request.bUntilReleased ? TNumericLimits<double>::Max()
		: Start + (1.0 - StartWeight) * Request.BlendInTime + Request.Duration;
	ReleaseWeight = 1.f;
	bReleased = false;
}

float FWcTimeDilationEntry::Weight(double Now) const
{
	if (Now >= ReleaseAt)
	{
		if (Expired(Now)) return 0.f;
		return ReleaseWeight * static_cast<float>(1.0 - (Now - ReleaseAt) / Request.BlendOutTime);
	}
	if (Request.BlendInTime <= 0.f) return 1.f;
	return static_cast<float>(FMath::Clamp(StartWeight + (Now - Start) / Request.BlendInTime, 0.0, 1.0));
}

bool FWcTimeDilationEntry::Expired(double Now) const
{
	return Now >= ReleaseAt + Request.BlendOutTime;
}

void FWcTimeDilationEntry::Release(double Now, bool bImmediate)
{
	if (bImmediate)
	{
		ReleaseAt = Now;
		Request.BlendOutTime = 0.f;
	}
	else if (Now < ReleaseAt)
	{
		ReleaseWeight = Weight(Now);
		ReleaseAt = Now;
		if (ReleaseWeight <= 0.f) Request.BlendOutTime = 0.f;
	}
	bReleased = true;
}

FWcTimeDilationHandle FWcTimeDilationTrack::Add(UObject* Source, const FWcTimeDilationRequest& Request, double Now)
{
	FWcTimeDilationEntry* Match = nullptr;
	if (Request.StackPolicy == EWcTimeDilationStackPolicy::Refresh)
	{
		Match = Entries.FindByPredicate([&](const FWcTimeDilationEntry& Entry)
		{
			return !Entry.bReleased && !Entry.Expired(Now) && Entry.Source.Get() == Source
				&& Entry.Request.StackPolicy == Request.StackPolicy;
		});
	}
	FWcTimeDilationEntry& Entry = Match ? *Match : Entries.AddDefaulted_GetRef();
	Entry.Source = Source;
	Entry.StartOrRefresh(Request, Now);
	const FWcTimeDilationHandle Result = Entry.Handle;
	Entries.Sort([](const FWcTimeDilationEntry& A, const FWcTimeDilationEntry& B) { return A.Request.Priority < B.Request.Priority; });
	return Result;
}

float FWcTimeDilationTrack::Resolve(double Now) const
{
	float Scale = 1.f;
	for (int32 Index = 0; Index < Entries.Num();)
	{
		const int32 Priority = Entries[Index].Request.Priority;
		float Layer = 1.f;
		do
		{
			const FWcTimeDilationEntry& Entry = Entries[Index++];
			// All peers interpolate from the same lower layer, independent of insertion order.
			Layer = FMath::Min(Layer, FMath::Lerp(Scale, Entry.Request.TimeScale, Entry.Weight(Now)));
		}
		while (Index < Entries.Num() && Entries[Index].Request.Priority == Priority);
		Scale = Layer;
	}
	return Scale;
}
