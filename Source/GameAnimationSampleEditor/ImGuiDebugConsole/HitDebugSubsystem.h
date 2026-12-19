#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "HitDebugSubsystem.generated.h"

// Value snapshots only. History must not keep actors or animation assets alive.
struct FHitDebugRecord
{
	double Time = 0;
	FName Attacker;
	FName Target;
	FName EffectId;
	FName Bone;
	FString Result;
	TOptional<EHitReactionDirection> Direction;
	EHitImpact Impact = EHitImpact::Light;
	float Damage = 0.f;
	float Multiplier = 1.f;
	float Armor = 0.f;
	float Applied = 0.f;
	TOptional<float> HealthBefore;
	TOptional<float> HealthAfter;
	bool bBlocking = false;
};

UCLASS(Transient)
class UHitDebugSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override
	{
		const UWorld* World = Cast<UWorld>(Outer);
		return World && World->IsGameWorld();
	}

	static void InstallObservers();
	static void RemoveObservers();

	struct FWindowInfo
	{
		int32 InstanceId;
		FName EffectId;
		float InlineDamage;
		int32 ShapeCount;
		int32 ValidShapes;
		int32 Targets;
	};

	static void GetWindows(const class UDamageShapeComponent& Trace, TArray<FWindowInfo>& Out);

	const FString* LastReaction(const UDamageHitProcessComponent* Processor) const
	{
		return Reactions.Find(Processor);
	}

	static constexpr int32 Capacity = 64;
	bool bPaused = false;

	void Record(FHitDebugRecord&& Hit)
	{
		if (bPaused)
		{
			return;
		}
		if (History.Num() == Capacity)
		{
			History.RemoveAt(0, 1, EAllowShrinking::No);
		}
		History.Add(MoveTemp(Hit));
	}

	const TArray<FHitDebugRecord>& GetHistory() const
	{
		return History;
	}

	void Clear()
	{
		History.Reset();
	}

private:
	TArray<FHitDebugRecord> History;
	TMap<TWeakObjectPtr<const UDamageHitProcessComponent>, FString> Reactions;
};
