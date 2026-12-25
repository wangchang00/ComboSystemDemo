#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "DamageShapeComponent.generated.h"

class FPrimitiveDrawInterface;

UENUM(BlueprintType)
enum class EDamageTraceMethod : uint8
{
	ShapeTrace,
	WeaponTrace UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EDamageTraceShape : uint8
{
	Sphere, Box, Capsule
};

USTRUCT(BlueprintType)
struct GAMEANIMATIONSAMPLE_API FDamageTraceBody
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
	EDamageTraceShape Shape = EDamageTraceShape::Sphere;

	/** Bone or socket on the notifying mesh. None uses mesh space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
	FName SocketName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
	FTransform LocalTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape", meta=(ClampMin="0.1", EditCondition="Shape != EDamageTraceShape::Box", EditConditionHides))
	float Radius = 30.f;

	/** Includes the capsule end caps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape", meta=(ClampMin="0.1", EditCondition="Shape == EDamageTraceShape::Capsule", EditConditionHides))
	float HalfHeight = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape", meta=(EditCondition="Shape == EDamageTraceShape::Box", EditConditionHides))
	FVector BoxExtent = FVector(40, 20, 20);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Shape")
	FLinearColor Color = FLinearColor(1.f, 0.15f, 0.02f);
};

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class GAMEANIMATIONSAMPLE_API UDamageShapeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDamageShapeComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trace")
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Trace")
	bool bDrawDebug = false;

	// The notify owns configuration only. Each playback on each mesh has its own window.
	using FWindowKey = TTuple<TWeakObjectPtr<USkeletalMeshComponent>, TWeakObjectPtr<UObject>, int32>;
	void BeginShapeTrace(const FWindowKey& Key, const TArray<FDamageTraceBody>& Shapes, FName HitEffectId, float InlineDamage);
	void UpdateShapeTrace(const FWindowKey& Key, const TArray<FDamageTraceBody>& Shapes);
	void EndShapeTrace(const FWindowKey& Key);

#if WITH_EDITOR
	static void DrawShapePreview(FPrimitiveDrawInterface* PDI, USkeletalMeshComponent* Mesh, const TArray<FDamageTraceBody>& Shapes);
#endif

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	struct FResolvedDamageBody;
	static bool ResolveBody(const USkeletalMeshComponent& Mesh, const FDamageTraceBody& Body, FResolvedDamageBody& Out);

#if WITH_EDITOR
	friend class UHitDebugSubsystem;
#endif
	struct FWindow
	{
		FName HitEffectId = NAME_None;
		float InlineDamage = 0.f;
		TSet<TWeakObjectPtr<AActor>> HitActors;
		TArray<TOptional<FVector>> Previous;
	};
	TMap<FWindowKey, TSharedPtr<FWindow>> Windows;
};
