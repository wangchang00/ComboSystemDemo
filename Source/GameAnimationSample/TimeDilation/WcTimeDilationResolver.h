#pragma once

#include "WcTimeDilationTypes.h"

struct FWcTimeDilationEntry
{
	FWcTimeDilationRequest Request;
	FWcTimeDilationHandle Handle;
	TWeakObjectPtr<UObject> Source;
	double Start = 0;
	double ReleaseAt = 0;
	float StartWeight = 0;
	float ReleaseWeight = 1;
	bool bReleased = false;

	void StartOrRefresh(const FWcTimeDilationRequest& InRequest, double Now);
	float Weight(double Now) const;
	bool Expired(double Now) const;
	void Release(double Now, bool bImmediate);
};

/** One track owns either the world's base dilation or one actor's custom dilation. */
struct FWcTimeDilationTrack
{
	bool bWorld = false;
	TWeakObjectPtr<AActor> Target;
	float Baseline = 1.f;
	float LastApplied = 1.f;
	TArray<FWcTimeDilationEntry> Entries;

	FWcTimeDilationHandle Add(UObject* Source, const FWcTimeDilationRequest& Request, double Now);
	float Resolve(double Now) const;
};
