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
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

bool UFocusComponent::IsFocusCharacterAlive(const AWcCharacter* Character)
{
	return IsValid(Character) && !Character->IsActorBeingDestroyed()
		&& IsValid(Character->AttributeSet) && Character->AttributeSet->GetHealth() > 0.f;
}

const FFocusTargetConfig* UFocusComponent::GetTargetConfig(const AWcCharacter& Character)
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
struct UFocusComponent::FFocusAnchor
{
	USceneComponent* Parent;
	FName Socket;
	FVector Offset;

	FVector Location() const
	{
		return Parent->GetSocketTransform(Socket).TransformPositionNoScale(Offset);
	}
};

UFocusComponent::FFocusAnchor UFocusComponent::ResolveAnchor(const AWcCharacter& Character)
{
	const auto* Config = GetTargetConfig(Character);
	auto* Mesh = IsValid(Character.DisplayMesh) ? Character.DisplayMesh.Get() : Character.GetMesh();
	if (Config && IsValid(Mesh) && !Config->FocusSocketName.IsNone() && Mesh->DoesSocketExist(Config->FocusSocketName))
	{
		return {Mesh, Config->FocusSocketName, FVector::ZeroVector};
	}
	return {Character.GetRootComponent(), NAME_None, Config ? Config->FallbackOffset : FVector::ZeroVector};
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

AWcCharacter* UFocusComponent::FindTarget(TOptional<FVector2D> SwitchDirection) const
{
	const auto* OwnerCharacter = Cast<AWcCharacter>(GetOwner());
	const float Radius = FMath::Min(FocusConfig.SearchRadius, FocusConfig.MaxFocusDistance);
	if (!IsRegistered() || !IsFocusCharacterAlive(OwnerCharacter) || Radius <= 0.f)
	{
		return nullptr;
	}

	FVector Eye;
	FRotator Rotation;
	const auto* PC = Cast<APlayerController>(OwnerCharacter->GetController());
	if (PC)
	{
		PC->GetPlayerViewPoint(Eye, Rotation);
	}
	else
	{
		Eye = GetOwnerFocusLocation();
		Rotation = OwnerCharacter->GetActorRotation();
	}

	// 一次切锁只取一次投影矩阵。两个轴使用同一尺度，避免宽屏拉偏斜向输入。
	const auto* Local = PC ? PC->GetLocalPlayer() : nullptr;
	FSceneViewProjectionData Projection;
	FMatrix ViewProjection = FMatrix::Identity;
	FVector2D Origin;
	double ScreenWidth = 2.;
	const auto Project = [&](const FVector& Point, FVector2D& Out)
	{
		if (Local)
		{
			return FSceneView::ProjectWorldToScreen(Point, Projection.GetConstrainedViewRect(), ViewProjection, Out);
		}
		// 无本地视口的独立逻辑测试使用相机平面，保持相同的轴向与透视关系。
		const FVector View = Rotation.UnrotateVector(Point - Eye);
		if (View.X <= UE_SMALL_NUMBER) return false;
		Out = FVector2D(View.Y, -View.Z) / View.X;
		return true;
	};
	if (SwitchDirection)
	{
		if (Local)
		{
			if (!Local->ViewportClient || !Local->ViewportClient->Viewport ||
				!Local->GetProjectionData(Local->ViewportClient->Viewport, Projection)) return nullptr;
			ViewProjection = Projection.ComputeViewProjectionMatrix();
			ScreenWidth = Projection.GetConstrainedViewRect().Width();
		}
		if (ScreenWidth <= 0. || !Project(GetFocusLocation(), Origin)) return nullptr;
	}
	const double SwitchDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(FocusConfig.SwitchHalfAngle, 1.f, 90.f)));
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
		const FVector Point = ResolveAnchor(*Candidate).Location();
		double Score;
		if (SwitchDirection)
		{
			FVector2D ScreenPoint;
			if (!Project(Point, ScreenPoint)) continue;
			// 当前锁定点暂时越出画面时仍可作为起点，新目标必须在可见画面内。
			if (Local)
			{
				const FIntRect& Rect = Projection.GetConstrainedViewRect();
				if (ScreenPoint.X < Rect.Min.X || ScreenPoint.X >= Rect.Max.X ||
					ScreenPoint.Y < Rect.Min.Y || ScreenPoint.Y >= Rect.Max.Y) continue;
			}
			const FVector2D Offset = ScreenPoint - Origin;
			const double Length = Offset.Size();
			if (Length <= UE_SMALL_NUMBER) continue;
			const double Alignment = FVector2D::DotProduct(Offset / Length, *SwitchDirection);
			if (Alignment <= 0. || Alignment < SwitchDot) continue;
			// 优先匹配输入方向，方向接近时优先切到相邻锁定点。
			Score = Alignment - 0.5 * Length / ScreenWidth;
		}
		else
		{
			const FVector View = Rotation.UnrotateVector(Point - Eye);
			const double Dot = View.GetSafeNormal().X;
			if (View.X <= UE_SMALL_NUMBER || Dot < MinDot) continue;
			Score = FocusConfig.AngleWeight * Dot + FocusConfig.DistanceWeight * (1. - Distance / Radius);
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
	return SwitchFocusByDirection(FVector2D(Direction == EFocusSwitchDirection::Right ? 1. : -1., 0.));
}

bool UFocusComponent::SwitchFocusByDirection(FVector2D ScreenDirection)
{
	if (!IsFocusing() || ScreenDirection.ContainsNaN() || !ScreenDirection.Normalize()
		|| GetWorld()->GetTimeSeconds() < NextSwitchTime)
	{
		return false;
	}
	if (auto* Target = FindTarget(ScreenDirection))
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
