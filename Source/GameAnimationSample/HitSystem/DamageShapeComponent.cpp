#include "DamageShapeComponent.h"

#include "CollisionShape.h"
#include "Components/SkeletalMeshComponent.h"
#include "DamageHitProcessComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "PrimitiveDrawingUtils.h"
#endif

namespace
{
	struct FResolvedDamageBody
	{
		FVector Position;
		FQuat Rotation;
		FCollisionShape Collision;
	};

	// Use identical geometry for Chaos, runtime debug drawing and Persona.
	bool ResolveBody(const USkeletalMeshComponent& Mesh, const FDamageTraceBody& Body, FResolvedDamageBody& Out)
	{
		if (!Body.SocketName.IsNone() && !Mesh.DoesSocketExist(Body.SocketName))
		{
			return false;
		}
		const FTransform Parent = Body.SocketName.IsNone() ? Mesh.GetComponentTransform() : Mesh.GetSocketTransform(Body.SocketName);
		const FTransform World = Body.LocalTransform * Parent;
		Out.Position = World.GetLocation();
		Out.Rotation = World.GetRotation();
		const FVector Scale = World.GetScale3D().GetAbs();
		switch (Body.Shape)
		{
		case EDamageTraceShape::Box:
			Out.Collision = FCollisionShape::MakeBox((Body.BoxExtent.GetAbs() * Scale).ComponentMax(FVector(0.1)));
			break;
		case EDamageTraceShape::Capsule:
		{
			const float Radius = FMath::Max(0.1, Body.Radius * FMath::Max(Scale.X, Scale.Y));
			Out.Collision = FCollisionShape::MakeCapsule(Radius, FMath::Max(double(Radius), Body.HalfHeight * Scale.Z));
			break;
		}
		default:
			Out.Collision = FCollisionShape::MakeSphere(FMath::Max(0.1, Body.Radius * Scale.GetMax()));
		}
		return true;
	}
}

UDamageShapeComponent::UDamageShapeComponent()
{
	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECC_Pawn));
}

void UDamageShapeComponent::BeginShapeTrace(const FWindowKey& Key, const TArray<FDamageTraceBody>& Shapes, FName HitEffectId, float InlineDamage)
{
	for (auto It = Windows.CreateIterator(); It; ++It)
	{
		if (!It.Key().Get<0>().IsValid() || !It.Key().Get<1>().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	auto Window = MakeShared<FWindow>();
	Window->HitEffectId = HitEffectId;
	Window->InlineDamage = InlineDamage;
	Windows.Add(Key, Window);
	UpdateShapeTrace(Key, Shapes);
}

void UDamageShapeComponent::UpdateShapeTrace(const FWindowKey& Key, const TArray<FDamageTraceBody>& Shapes)
{
	USkeletalMeshComponent* Mesh = Key.Get<0>().Get();
	AActor* OwnerActor = GetOwner();
	if (!Mesh || !IsValid(OwnerActor) || Mesh->GetOwner() != OwnerActor || !OwnerActor->HasAuthority() ||
		!GetWorld() || !GetWorld()->IsGameWorld() || ObjectTypes.IsEmpty())
	{
		return;
	}

	// Reactions can stop a montage and remove a window during ProcessHit.
	const TSharedPtr<FWindow> Window = Windows.FindRef(Key);
	if (!Window)
	{
		return;
	}
	Window->Previous.SetNum(Shapes.Num());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DamageShape), false, OwnerActor);
	Params.bFindInitialOverlaps = true;
	const FCollisionObjectQueryParams Objects(ObjectTypes);
	TArray<FHitResult> Hits;
	for (int32 Index = 0; Index < Shapes.Num(); ++Index)
	{
		const FDamageTraceBody& Body = Shapes[Index];
		FResolvedDamageBody Pose;
		auto& Previous = Window->Previous[Index];
		if (!ResolveBody(*Mesh, Body, Pose))
		{
			Previous.Reset();
			continue;
		}
		const FVector Start = Previous.Get(Pose.Position);
		Previous = Pose.Position;
		Hits.Reset();
		GetWorld()->SweepMultiByObjectType(Hits, Start, Pose.Position, Pose.Rotation, Objects, Pose.Collision, Params);

#if ENABLE_DRAW_DEBUG
		if (bDrawDebug)
		{
			const FColor Color = Body.Color.ToFColor(true);
			DrawDebugLine(GetWorld(), Start, Pose.Position, Color);
			switch (Body.Shape)
			{
			case EDamageTraceShape::Box:
				DrawDebugBox(GetWorld(), Pose.Position, Pose.Collision.GetBox(), Pose.Rotation, Color);
				break;
			case EDamageTraceShape::Capsule:
				DrawDebugCapsule(GetWorld(), Pose.Position, Pose.Collision.GetCapsuleHalfHeight(), Pose.Collision.GetCapsuleRadius(), Pose.Rotation, Color);
				break;
			default:
				DrawDebugSphere(GetWorld(), Pose.Position, Pose.Collision.GetSphereRadius(), 24, Color);
			}
		}
#endif
		for (const FHitResult& Result : Hits)
		{
			AActor* Target = Result.GetActor();
			if (!IsValid(Target) || Window->HitActors.Contains(Target))
			{
				continue;
			}
			if (auto* Processor = Target->FindComponentByClass<UDamageHitProcessComponent>())
			{
				Window->HitActors.Add(Target);
				FDamageHitContext Context;
				Context.Attacker = OwnerActor;
				Context.Hit = Result;
				Context.HitEffectId = Window->HitEffectId;
				Context.BaseDamage = Window->InlineDamage;
				Processor->ProcessHit(Context);
				if (!IsValid(this) || !IsValid(Mesh) || !IsValid(OwnerActor) || Windows.FindRef(Key) != Window)
				{
					return;
				}
			}
		}
	}
}

void UDamageShapeComponent::EndShapeTrace(const FWindowKey& Key)
{
	Windows.Remove(Key);
}

void UDamageShapeComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Windows.Reset();
	Super::EndPlay(Reason);
}

#if WITH_EDITOR
void UDamageShapeComponent::DrawShapePreview(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* Mesh, const TArray<FDamageTraceBody>& Shapes)
{
	for (const FDamageTraceBody& Body : Shapes)
	{
		FResolvedDamageBody Pose;
		if (!ResolveBody(*Mesh, Body, Pose))
		{
			continue;
		}
		const auto& Shape = Pose.Collision;
		const FQuat& Q = Pose.Rotation;
		switch (Body.Shape)
		{
		case EDamageTraceShape::Box:
			DrawWireBox(PDI, FTransform(Q, Pose.Position).ToMatrixNoScale(), FBox(-Shape.GetBox(), Shape.GetBox()), Body.Color, SDPG_Foreground, 1.5f);
			break;
		case EDamageTraceShape::Capsule:
			DrawWireCapsule(PDI, Pose.Position, Q.GetAxisX(), Q.GetAxisY(), Q.GetAxisZ(), Body.Color,
				Shape.GetCapsuleRadius(), Shape.GetCapsuleHalfHeight(), 24, SDPG_Foreground, 1.5f);
			break;
		default:
			DrawWireSphere(PDI, Pose.Position, Body.Color, Shape.GetSphereRadius(), 24, SDPG_Foreground, 1.5f);
		}
	}
}
#endif
