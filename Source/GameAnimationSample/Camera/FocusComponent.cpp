#include "FocusComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/CapsuleComponent.h"
#include "Components/WidgetComponent.h"
#include "GameAnimationSample/Character/WcPlayerCharacter.h"
#include "GameAnimationSample/Data/TableDefine.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

namespace
{
	bool IsFocusCharacterAlive(const AWcCharacter* Character)
	{
		return IsValid(Character) && !Character->IsActorBeingDestroyed()
			&& IsValid(Character->AttributeSet) && Character->AttributeSet->GetHealth() > 0.f;
	}

	const FFocusTargetConfig* GetTargetConfig(const AWcCharacter& Character)
	{
		// 手动放置且未指定怪物 ID 的角色沿用默认值，填写了无效 ID 时禁止锁定。
		static const FFocusTargetConfig Defaults;
		if (Character.MonsterId.IsNone())
		{
			return &Defaults;
		}
		const FMonsterTableRow* Row = Character.FindMonsterRow();
		return Row ? &Row->FocusTarget : nullptr;
	}

	// 视线检测和屏幕标记共用同一挂点。无有效骨骼时使用角色局部偏移。
	struct FFocusAnchor
	{
		USceneComponent* Parent;
		FName Socket;
		FVector Offset;

		FVector Location() const
		{
			return Parent->GetSocketTransform(Socket).TransformPositionNoScale(Offset);
		}
	};

	FFocusAnchor ResolveAnchor(const AWcCharacter& Character)
	{
		const auto* Config = GetTargetConfig(Character);
		auto* Mesh = IsValid(Character.DisplayMesh) ? Character.DisplayMesh.Get() : Character.GetMesh();
		if (Config && IsValid(Mesh) && !Config->FocusSocketName.IsNone() && Mesh->DoesSocketExist(Config->FocusSocketName))
		{
			return {Mesh, Config->FocusSocketName, FVector::ZeroVector};
		}
		return {Character.GetRootComponent(), NAME_None, Config ? Config->FallbackOffset : FVector::ZeroVector};
	}
}

UFocusComponent::UFocusComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	static ConstructorHelpers::FClassFinder<UUserWidget> Marker(TEXT("/Game/Widgets/WBP_FocusMarker"));
	FocusMarkerClass = Marker.Class;
}

void UFocusComponent::ShowMarker(AWcCharacter& Target)
{
	const auto* Pawn = Cast<APawn>(GetOwner());
	auto* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!FocusMarkerClass || !IsValid(Player) || !Player->GetLocalPlayer() || !GetWorld()->GetGameViewport())
	{
		HideMarker();
		return;
	}

	// 标记归主角持有，切换时只改变挂接位置，屏幕投影交给 UE。
	if (!IsValid(FocusMarker))
	{
		FocusMarker = NewObject<UWidgetComponent>(GetOwner(), NAME_None, RF_Transient);
		FocusMarker->SetWidgetSpace(EWidgetSpace::Screen);
		FocusMarker->SetWidgetClass(FocusMarkerClass);
		FocusMarker->SetDrawAtDesiredSize(true);
		FocusMarker->SetPivot(FVector2D(0.5, 0.5));
		FocusMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FocusMarker->SetGenerateOverlapEvents(false);
		FocusMarker->SetOwnerPlayer(Player->GetLocalPlayer());
		FocusMarker->RegisterComponent();
	}

	const FFocusAnchor Anchor = ResolveAnchor(Target);
	if (!FocusMarker->AttachToComponent(Anchor.Parent, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Anchor.Socket))
	{
		HideMarker();
		return;
	}
	FocusMarker->SetWorldLocation(Anchor.Location());
	FocusMarker->SetOwnerPlayer(Player->GetLocalPlayer());
	FocusMarker->SetVisibility(true);
	FocusMarker->SetComponentTickEnabled(true);

	// 首次显示直接使用当前比例。切换目标时从原比例平滑过渡。
	UpdateMarkerScale(0.f, !IsComponentTickEnabled());
	SetComponentTickEnabled(MarkerScaleConfig.bEnabled);
}

void UFocusComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateMarkerScale(DeltaTime, false);
}

void UFocusComponent::UpdateMarkerScale(float DeltaTime, bool bImmediate)
{
	auto* Widget = IsValid(FocusMarker) ? FocusMarker->GetUserWidgetObject() : nullptr;
	if (!IsValid(Widget))
	{
		return;
	}
	const auto& Config = MarkerScaleConfig;
	if (!Config.bEnabled)
	{
		Widget->SetRenderScale(FVector2D(1., 1.));
		SetComponentTickEnabled(false);
		return;
	}

	const auto* Target = Cast<AWcCharacter>(GetFocusTarget());
	const auto* Capsule = Target ? Target->GetCapsuleComponent() : nullptr;
	const auto* Player = Widget->GetOwningPlayer();
	if (!IsValid(Capsule) || !IsValid(Player))
	{
		return;
	}

	// 只投影胶囊体两端计算高度，屏幕位置仍由 WidgetComponent 负责。
	const FVector Center = Capsule->GetComponentLocation();
	const FVector Extent = Capsule->GetUpVector() * Capsule->GetScaledCapsuleHalfHeight();
	FVector2D Top, Bottom;
	if (!Player->ProjectWorldLocationToScreen(Center + Extent, Top, true)
		|| !Player->ProjectWorldLocationToScreen(Center - Extent, Bottom, true))
	{
		return;
	}

	const float DPI = UWidgetLayoutLibrary::GetViewportScale(this);
	if (DPI <= UE_SMALL_NUMBER)
	{
		return;
	}
	const float Height = FMath::Abs(Top.Y - Bottom.Y) / DPI;
	const float Min = FMath::Max(Config.MinScale, 0.01f);
	const float Max = FMath::Max(Config.MaxScale, Min);
	const float Desired = FMath::Clamp(Height / FMath::Max(Config.ReferenceHeight, 1.f), Min, Max);
	const float Current = Widget->GetRenderTransform().Scale.X;
	const float Scale = bImmediate ? Desired : FMath::FInterpTo(Current, Desired, DeltaTime, Config.InterpSpeed);
	const float Clamped = FMath::Clamp(Scale, Min, Max);
	Widget->SetRenderScale(FVector2D(Clamped, Clamped));
}

void UFocusComponent::HideMarker()
{
	SetComponentTickEnabled(false);
	if (IsValid(FocusMarker))
	{
		FocusMarker->SetVisibility(false);
		FocusMarker->SetOwnerPlayer(nullptr);
		FocusMarker->SetComponentTickEnabled(false);
		FocusMarker->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}
}

FVector UFocusComponent::GetOwnerFocusLocation() const
{
	const auto* Character = Cast<AWcCharacter>(GetOwner());
	return IsValid(Character) ? ResolveAnchor(*Character).Location() : FVector::ZeroVector;
}

FVector UFocusComponent::GetFocusLocation() const
{
	const auto* Target = Cast<AWcCharacter>(GetFocusTarget());
	return IsValid(Target) ? ResolveAnchor(*Target).Location() : FVector::ZeroVector;
}

bool UFocusComponent::IsTargetAllowed_Implementation(AActor* Target) const
{
	return true;
}

TOptional<EFocusLostReason> UFocusComponent::GetInvalidReason(AWcCharacter* Target) const
{
	if (!IsFocusCharacterAlive(Cast<AWcCharacter>(GetOwner())))
	{
		return EFocusLostReason::OwnerDead;
	}
	if (!IsValid(Target) || Target->IsActorBeingDestroyed())
	{
		return EFocusLostReason::TargetDestroyed;
	}
	if (!IsFocusCharacterAlive(Target))
	{
		return EFocusLostReason::TargetDead;
	}
	const FFocusTargetConfig* Config = GetTargetConfig(*Target);
	if (Target == GetOwner() || Target->IsA<AWcPlayerCharacter>() || !Config
		|| !Config->bCanBeFocused || !IsTargetAllowed(Target))
	{
		return EFocusLostReason::TargetInvalid;
	}
	if (GetOwner()->GetDistanceTo(Target) > FocusConfig.MaxFocusDistance)
	{
		return EFocusLostReason::OutOfRange;
	}
	return {};
}

bool UFocusComponent::HasSight(const AWcCharacter& Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(FocusSight), false, GetOwner());
	Params.AddIgnoredActor(&Target);
	return !GetWorld()->LineTraceTestByChannel(GetOwnerFocusLocation(),
		ResolveAnchor(Target).Location(), ECC_Visibility, Params);
}

bool UFocusComponent::CanFocusTarget(AActor* Target) const
{
	auto* Character = Cast<AWcCharacter>(Target);
	return IsRegistered() && Character && Character->GetWorld() == GetWorld()
		&& !GetInvalidReason(Character).IsSet() && HasSight(*Character);
}

AWcCharacter* UFocusComponent::FindTarget(TOptional<EFocusSwitchDirection> Switch) const
{
	const auto* OwnerCharacter = Cast<AWcCharacter>(GetOwner());
	const float Radius = FMath::Min(FocusConfig.SearchRadius, FocusConfig.MaxFocusDistance);
	if (!IsRegistered() || !IsFocusCharacterAlive(OwnerCharacter) || Radius <= 0.f)
	{
		return nullptr;
	}

	FVector Eye;
	FRotator Rotation;
	if (const auto* PC = Cast<APlayerController>(OwnerCharacter->GetController()))
	{
		PC->GetPlayerViewPoint(Eye, Rotation);
	}
	else
	{
		Eye = GetOwnerFocusLocation();
		Rotation = OwnerCharacter->GetActorRotation();
	}

	// 用视图空间的横向和高度分量除以深度，得到相对屏幕位置，无需依赖实际视口。
	const FVector Current = Switch ? Rotation.UnrotateVector(GetFocusLocation() - Eye) : FVector::ZeroVector;
	const FVector2D Center = Current.X > UE_SMALL_NUMBER
		? FVector2D(Current.Y, Current.Z) / Current.X : FVector2D::ZeroVector;
	const double MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(FocusConfig.SearchHalfAngle, 0.f, 89.f)));
	TArray<FOverlapResult> Hits;
	GetWorld()->OverlapMultiByObjectType(Hits, OwnerCharacter->GetActorLocation(), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius),
		FCollisionQueryParams(SCENE_QUERY_STAT(FocusSearch), false, OwnerCharacter));

	TSet<AWcCharacter*> Seen;
	AWcCharacter* Best = nullptr;
	double BestScore = -TNumericLimits<double>::Max();
	for (const FOverlapResult& Hit : Hits)
	{
		auto* Candidate = Cast<AWcCharacter>(Hit.GetActor());
		if (!Candidate || Candidate == GetFocusTarget() || Seen.Contains(Candidate))
		{
			continue;
		}
		Seen.Add(Candidate);
		const double Distance = OwnerCharacter->GetDistanceTo(Candidate);
		if (Distance > Radius || GetInvalidReason(Candidate).IsSet())
		{
			continue;
		}
		const FVector View = Rotation.UnrotateVector(ResolveAnchor(*Candidate).Location() - Eye);
		const double Dot = View.GetSafeNormal().X;
		if (View.X <= UE_SMALL_NUMBER || Dot < MinDot)
		{
			continue;
		}

		double Score = FocusConfig.AngleWeight * Dot + FocusConfig.DistanceWeight * (1. - Distance / Radius);
		// 首次锁定按视角和距离评分，换目标时优先寻找指定一侧离当前锁定点最近的目标。
		if (Switch)
		{
			const FVector2D Offset = FVector2D(View.Y, View.Z) / View.X - Center;
			const double Side = *Switch == EFocusSwitchDirection::Right ? Offset.X : -Offset.X;
			if (Side <= UE_SMALL_NUMBER)
			{
				continue;
			}
			Score = -Offset.Size() - 0.1 * Distance / Radius;
		}
		if (Score > BestScore && HasSight(*Candidate))
		{
			Best = Candidate;
			BestScore = Score;
		}
	}
	return Best;
}

void UFocusComponent::ToggleFocus()
{
	if (IsFocusing())
	{
		StopFocus();
	}
	else
	{
		StartFocus();
	}
}

bool UFocusComponent::StartFocus()
{
	if (IsFocusing())
	{
		return true;
	}
	if (auto* Target = FindTarget())
	{
		ChangeTarget(*Target);
		return true;
	}
	return false;
}

bool UFocusComponent::SetFocusTarget(AActor* Target)
{
	if (!CanFocusTarget(Target))
	{
		return false;
	}
	if (Target != GetFocusTarget())
	{
		ChangeTarget(*CastChecked<AWcCharacter>(Target));
	}
	return true;
}

bool UFocusComponent::SwitchFocusTarget(EFocusSwitchDirection Direction)
{
	if (!IsFocusing() || GetWorld()->GetTimeSeconds() < NextSwitchTime)
	{
		return false;
	}
	if (auto* Target = FindTarget(Direction))
	{
		NextSwitchTime = GetWorld()->GetTimeSeconds() + FocusConfig.SwitchCooldown;
		ChangeTarget(*Target);
		return true;
	}
	return false;
}

void UFocusComponent::ChangeTarget(AWcCharacter& Target)
{
	// 弱引用因对象销毁而失效时仍处于锁定流程，自动换目标需要保留原定时器。
	const bool bStarting = FocusTarget.IsExplicitlyNull();
	AActor* Previous = GetFocusTarget();
	FocusTarget = &Target;
	LostSightSince = -1.;
	ShowMarker(Target);
	if (bStarting)
	{
		GetWorld()->GetTimerManager().SetTimer(CheckTimer, this, &UFocusComponent::CheckFocus,
			FMath::Max(0.01f, FocusConfig.CheckInterval), true);
		OnFocusStarted.Broadcast(&Target);
	}
	else
	{
		OnFocusTargetChanged.Broadcast(Previous, &Target);
	}
}

void UFocusComponent::CheckFocus()
{
	auto* Target = Cast<AWcCharacter>(GetFocusTarget());
	auto Reason = GetInvalidReason(Target);
	if (!Reason)
	{
		if (HasSight(*Target))
		{
			LostSightSince = -1.;
			return;
		}
		// 从首次检测到遮挡时开始计时，避免短暂遮挡导致锁定闪断。
		const double Now = GetWorld()->GetTimeSeconds();
		if (LostSightSince < 0.)
		{
			LostSightSince = Now;
		}
		if (Now - LostSightSince < FocusConfig.LostSightDuration)
		{
			return;
		}
		Reason = EFocusLostReason::LostSight;
	}

	if (FocusConfig.bAutoSwitchTarget && (*Reason == EFocusLostReason::TargetDead
		|| *Reason == EFocusLostReason::TargetDestroyed))
	{
		if (auto* Replacement = FindTarget())
		{
			ChangeTarget(*Replacement);
			return;
		}
	}
	ClearFocus(*Reason);
}

void UFocusComponent::StopFocus()
{
	ClearFocus(EFocusLostReason::Manual);
}

void UFocusComponent::ClearFocus(EFocusLostReason Reason)
{
	if (FocusTarget.IsExplicitlyNull())
	{
		return;
	}
	AActor* Previous = GetFocusTarget();
	FocusTarget.Reset();
	HideMarker();
	GetWorld()->GetTimerManager().ClearTimer(CheckTimer);
	NextSwitchTime = 0.;
	OnFocusEnded.Broadcast(Previous, Reason);
}

void UFocusComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetComponentTickEnabled(false);
	if (IsValid(FocusMarker))
	{
		FocusMarker->DestroyComponent();
		FocusMarker = nullptr;
	}
	GetWorld()->GetTimerManager().ClearTimer(CheckTimer);
	FocusTarget.Reset();
	Super::EndPlay(EndPlayReason);
}
