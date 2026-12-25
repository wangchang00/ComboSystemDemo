#include "AnimNotifyState_ShapeTrace.h"

#include "Animation/AnimNotifyQueue.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameAnimationSample/Data/DataTableManager.h"

UDamageShapeComponent* UAnimNotifyState_ShapeTrace::FindTraceManager(USkeletalMeshComponent* Mesh)
{
	AActor* Owner = IsValid(Mesh) ? Mesh->GetOwner() : nullptr;
	if (!IsValid(Owner) || !Owner->HasAuthority() || !Mesh->GetWorld() || !Mesh->GetWorld()->IsGameWorld())
	{
		return nullptr;
	}
	return Owner->FindComponentByClass<UDamageShapeComponent>();
}

UAnimNotifyState_ShapeTrace::UAnimNotifyState_ShapeTrace()
{
	Shapes.AddDefaulted();
#if WITH_EDITORONLY_DATA
	bShouldFireInEditor = false;
	NotifyColor = FColor(235, 95, 35);
#endif
}

TArray<FString> UAnimNotifyState_ShapeTrace::GetHitEffectIds() const
{
	TArray<FString> Options{FName(NAME_None).ToString()};
	if (const UDataTable* Table = UDataTableManager::GetConfiguredTable(EGameTable::HitEffect))
	{
		for (FName Id : Table->GetRowNames())
		{
			Options.Add(Id.ToString());
		}
	}
	return Options;
}

void UAnimNotifyState_ShapeTrace::NotifyBegin(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float TotalDuration, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyBegin(MeshComp, Animation, TotalDuration, EventReference);
	if (auto* Manager = FindTraceManager(MeshComp))
	{
		Manager->BeginShapeTrace({MeshComp, this, EventReference.GetNotifyInstanceID()}, Shapes, HitEffectId, BaseDamage);
	}
}

void UAnimNotifyState_ShapeTrace::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	Super::NotifyTick(MeshComp, Animation, FrameDeltaTime, EventReference);
	if (auto* Manager = FindTraceManager(MeshComp))
	{
		Manager->UpdateShapeTrace({MeshComp, this, EventReference.GetNotifyInstanceID()}, Shapes);
	}
}

void UAnimNotifyState_ShapeTrace::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference)
{
	if (auto* Manager = FindTraceManager(MeshComp))
	{
		Manager->EndShapeTrace({MeshComp, this, EventReference.GetNotifyInstanceID()});
	}
	Super::NotifyEnd(MeshComp, Animation, EventReference);
}

#if WITH_EDITOR
void UAnimNotifyState_ShapeTrace::DrawInEditor(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp, const UAnimSequenceBase* Animation, const FAnimNotifyEvent& NotifyEvent) const
{
	const auto* Instance = MeshComp ? MeshComp->GetSingleNodeInstance() : nullptr;
	if (!PDI || !Instance)
	{
		return;
	}
	DrawPreviewAtTime(PDI, MeshComp, NotifyEvent, Instance->GetCurrentTime());
}

void UAnimNotifyState_ShapeTrace::DrawPreviewAtTime(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* MeshComp, const FAnimNotifyEvent& NotifyEvent, float Time) const
{
	if (Time >= NotifyEvent.GetTriggerTime() && Time <= NotifyEvent.GetEndTriggerTime())
	{
		UDamageShapeComponent::DrawShapePreview(PDI, MeshComp, Shapes);
	}
}
#endif
