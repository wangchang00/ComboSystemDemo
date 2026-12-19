#include "HitDebugSubsystem.h"

#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/Debug/HitObservation.h"
#include "GameAnimationSample/HitSystem/DamageCalculateComponent.h"
#include "GameAnimationSample/HitSystem/DamageShapeComponent.h"

namespace
{
	TOptional<float> ReadHealth(const AActor* Actor)
	{
		const auto* Character = Cast<AWcCharacter>(Actor);
		if (Character && IsValid(Character->AttributeSet))
		{
			return Character->AttributeSet->GetHealth();
		}
		return {};
	}

	const TCHAR* DescribeOutcome(EHitOutcome Outcome, const FHitDebugRecord& Hit)
	{
		switch (Outcome)
		{
		case EHitOutcome::Invulnerable: return TEXT("无敌");
		case EHitOutcome::SelfHit: return TEXT("自身命中");
		case EHitOutcome::InvalidTarget: return TEXT("目标不匹配");
		case EHitOutcome::MissingEffect: return TEXT("效果行缺失");
		case EHitOutcome::MissingCalculator: return TEXT("缺少结算组件");
		case EHitOutcome::Rejected: return TEXT("受击预处理拒绝");
		case EHitOutcome::Resolved:
			if (Hit.Applied <= 0.f)
			{
				return TEXT("未扣血");
			}
			return Hit.bBlocking ? TEXT("格挡受伤") : TEXT("命中");
		}
		return TEXT("未知");
	}

	FHitObservation::FCompletion ObserveHit(const UDamageHitProcessComponent& Processor, const FDamageHitContext& Context)
	{
		UWorld* World = Processor.GetWorld();
		auto* Debug = World ? World->GetSubsystem<UHitDebugSubsystem>() : nullptr;
		if (!Debug || Debug->bPaused)
		{
			return {};
		}

		AActor* Target = Processor.GetOwner();
		FHitDebugRecord Hit;
		Hit.Time = World->GetTimeSeconds();
		Hit.Attacker = IsValid(Context.Attacker) ? Context.Attacker->GetFName() : NAME_None;
		Hit.Target = Target->GetFName();
		Hit.EffectId = Context.HitEffectId;
		Hit.Bone = Context.Hit.BoneName;
		Hit.bBlocking = Processor.bBlocking;
		Hit.HealthBefore = ReadHealth(Target);

		// Called synchronously before ProcessHit returns. No context reference escapes the call.
		return [Debug, Target, &Context, Hit = MoveTemp(Hit)](EHitOutcome Outcome, float Applied,
			TOptional<EHitReactionDirection> Direction) mutable
		{
			if (!IsValid(Debug))
			{
				return;
			}
			Hit.Direction = Direction;
			Hit.Impact = Context.Impact;
			Hit.Damage = Context.BaseDamage;
			Hit.Multiplier = Context.DamageMultiplier;
			Hit.Applied = Applied;
			Hit.Result = DescribeOutcome(Outcome, Hit);
			if (IsValid(Target))
			{
				Hit.HealthAfter = ReadHealth(Target);
				if (const auto* Calculator = Target->FindComponentByClass<UDamageCalculateComponent>())
				{
					Hit.Armor = Calculator->Armor;
				}
			}
			Debug->Record(MoveTemp(Hit));
		};
	}
}

void UHitDebugSubsystem::InstallObservers()
{
	FHitObservation::Begin.BindStatic(&ObserveHit);
	FHitObservation::Reaction.BindLambda([](const UDamageHitProcessComponent& Processor,
		const FHitReactionAnimations* Group, UAnimMontage* Montage, bool bHasConfig)
	{
		auto* World = Processor.GetWorld();
		auto* Debug = World ? World->GetSubsystem<UHitDebugSubsystem>() : nullptr;
		if (!Debug)
		{
			return;
		}
		auto& Reactions = Debug->Reactions;
		if (!Reactions.Contains(&Processor))
		{
			for (auto It = Reactions.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid())
				{
					It.RemoveCurrent();
				}
			}
		}

		FString& Last = Reactions.FindOrAdd(&Processor);
		const auto* Character = Cast<AWcCharacter>(Processor.GetOwner());
		if (!bHasConfig)
		{
			Last = TEXT("缺少动画配置库");
		}
		else if (!Group)
		{
			Last = TEXT("缺少冲击力分组");
		}
		else if (!IsValid(Montage))
		{
			Last = TEXT("未配置该方向的 Montage");
		}
		else if (!Character || !Character->GetMesh() || !Character->GetMesh()->GetAnimInstance())
		{
			Last = TEXT("缺少动画实例");
		}
		else
		{
			Last = FString::Printf(TEXT("请求播放 %s"), *Montage->GetName());
		}
	});
}

void UHitDebugSubsystem::RemoveObservers()
{
	FHitObservation::Begin.Unbind();
	FHitObservation::Reaction.Unbind();
}

void UHitDebugSubsystem::GetWindows(const UDamageShapeComponent& Trace, TArray<FWindowInfo>& Out)
{
	Out.Reset(Trace.Windows.Num());
	for (const auto& Pair : Trace.Windows)
	{
		const auto& Window = *Pair.Value;
		int32 ValidShapes = 0;
		for (const auto& Position : Window.Previous)
		{
			ValidShapes += Position.IsSet() ? 1 : 0;
		}
		Out.Add(FWindowInfo{Pair.Key.Get<2>(), Window.HitEffectId, Window.InlineDamage,
			Window.Previous.Num(), ValidShapes, Window.HitActors.Num()});
	}
}
