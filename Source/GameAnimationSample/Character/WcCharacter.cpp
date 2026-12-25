#include "WcCharacter.h"
#include "GameAnimationSample/Data/CharacterAnimationConfig.h"
#include "GameAnimationSample/Data/DataTableManager.h"
#include "Engine/GameInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimInstance.h"
#include "Net/UnrealNetwork.h"

#include "GameAnimationSample/HitSystem/DamageShapeComponent.h"
#include "GameAnimationSample/HitSystem/BackForceComponent.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "GameAnimationSample/HitSystem/DamageCalculateComponent.h"
#include "GameAnimationSample/VFX/CharacterVFXComponent.h"
#include "GameAnimationSample/SFX/CharacterSFXComponent.h"

AWcCharacter::AWcCharacter()
{
	RetargetAnimClass = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(
		TEXT("/Game/Blueprints/RetargetedCharacters/ABP_GenericRetarget.ABP_GenericRetarget_C")));
	PrimaryActorTick.bCanEverTick = true;
	DamageShapeComponent = CreateDefaultSubobject<UDamageShapeComponent>("DamageShapeComponent");
	BackForceComponent = CreateDefaultSubobject<UBackForceComponent>("BackForceComponent");
	VFXComponent = CreateDefaultSubobject<UCharacterVFXComponent>("VFXComponent");
	SFXComponent = CreateDefaultSubobject<UCharacterSFXComponent>("SFXComponent");
	DamageHitProcessComponent = CreateDefaultSubobject<UDamageHitProcessComponent>("DamageHitProcessComponent");
	DamageCaculateComponent = CreateDefaultSubobject<UDamageCalculateComponent>("DamageCaculateComponent");
	ASCComponent = CreateDefaultSubobject<UWcAscComponent>("ASCComponent");
	AttributeSet = CreateDefaultSubobject<UWcAttributeSet>("AttributeSet");
}

void AWcCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AWcCharacter, MonsterId);
}

// Keep sounds and visuals on the same mesh, including retargeted monsters.
USceneComponent* AWcCharacter::FindEffectAttachParent(AActor* Actor, FName SocketName)
{
	if (!IsValid(Actor)) return nullptr;

	USceneComponent* Parent = Actor->GetRootComponent();
	if (ACharacter* Character = Cast<ACharacter>(Actor))
	{
		Parent = Character->GetMesh();
		const AWcCharacter* Wc = Cast<AWcCharacter>(Character);
		if (Wc && IsValid(Wc->DisplayMesh) && (SocketName.IsNone() || Wc->DisplayMesh->DoesSocketExist(SocketName)))
		{
			return Wc->DisplayMesh;
		}
	}
	return IsValid(Parent) && (SocketName.IsNone() || Parent->DoesSocketExist(SocketName)) ? Parent : nullptr;
}

const FMonsterTableRow* AWcCharacter::FindMonsterRow() const
{
	if (MonsterId.IsNone())
	{
		return nullptr;
	}

	UGameInstance* Instance = GetGameInstance();
	auto* Tables = Instance ? Instance->GetSubsystem<UDataTableManager>() : nullptr;
	return Tables
		? Tables->FindRow<FMonsterTableRow>(EGameTable::Monster, MonsterId) : nullptr;
}

UCharacterAnimationConfig* AWcCharacter::GetAnimationConfig() const
{
	const FMonsterTableRow* Row = FindMonsterRow();
	return Row ? Row->AnimationConfig.Get() : nullptr;
}

void AWcCharacter::InitializeMonsterAppearance(const FMonsterTableRow& Row)
{
	USkeletalMeshComponent* Driver = GetMesh();
	if (!Driver || Row.SkeletalMesh.IsNull())
	{
		return;
	}

	// Hidden meshes still need a current pose for root motion, notifies and socket traces.
	if (GetNetMode() == NM_DedicatedServer)
	{
		Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		return;
	}

	USkeletalMesh* Source = Driver->GetSkeletalMeshAsset();
	USkeletalMesh* Target = Row.SkeletalMesh.LoadSynchronous();
	if (!Source || !Target || Source == Target)
	{
		return;
	}

	const bool bSameSkeleton = Source->GetSkeleton() == Target->GetSkeleton();
	UClass* AnimClass = nullptr;
	const FName Tag = Row.RetargetTag;
	if (!bSameSkeleton)
	{
		if (Tag.IsNone())
		{
			UE_LOG(LogTemp, Warning, TEXT("Monster %s: RetargetTag is required for %s, keeping %s"),
				*MonsterId.ToString(), *Target->GetName(), *Source->GetName());
			return;
		}
		AnimClass = RetargetAnimClass.LoadSynchronous();
		if (!AnimClass || !Driver->GetAnimInstance())
		{
			UE_LOG(LogTemp, Warning, TEXT("Monster %s: no runtime retarget setup for %s, keeping %s"),
				*MonsterId.ToString(), *Target->GetName(), *Source->GetName());
			return;
		}
	}

	auto* Visual = NewObject<USkeletalMeshComponent>(this, TEXT("MonsterDisplayMesh"));
	Visual->SetupAttachment(Driver);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetGenerateOverlapEvents(false);
	Visual->SetCanEverAffectNavigation(false);
	Visual->SetSkeletalMesh(Target);
	if (bSameSkeleton)
	{
		Visual->SetLeaderPoseComponent(Driver);
	}
	else
	{
		Visual->ComponentTags.Add(Tag);
		Visual->SetAnimInstanceClass(AnimClass);
	}
	Visual->AddTickPrerequisiteComponent(Driver);
	Visual->RegisterComponent();
	if (!Visual->IsRegistered() || (!bSameSkeleton && !Visual->GetAnimInstance()))
	{
		Visual->DestroyComponent();
		UE_LOG(LogTemp, Warning, TEXT("Monster %s: failed to initialize display mesh %s"),
			*MonsterId.ToString(), *Target->GetName());
		return;
	}

	DisplayMesh = Visual;
	Driver->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Driver->SetVisibility(false, false);
}

void AWcCharacter::BeginPlay()
{
	// Initial replicated properties are available here on clients as well as the server.
	if (const FMonsterTableRow* Row = FindMonsterRow())
	{
		InitializeMonsterAppearance(*Row);
	}
	Super::BeginPlay();

	if (ASCComponent)
	{
		ASCComponent->InitAbilityActorInfo(this, this);
		ASCComponent->AddAttributeSetSubobject(AttributeSet);
	}
}

UAbilitySystemComponent* AWcCharacter::GetAbilitySystemComponent() const
{
	return ASCComponent;
}
