#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemInterface.h"
#include "GameAnimationSample/GAS/WcASCComponent.h"
#include "GameAnimationSample/GAS/WcAttributeSet.h"
#include "GameFramework/Character.h"
#include "WcCharacter.generated.h"

UCLASS()
class GAMEANIMATIONSAMPLE_API AWcCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AWcCharacter();

	// Row name in DT_Monster for monster blueprints derived directly from this class.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Replicated, Category="Monster")
	FName MonsterId = NAME_None;

	// Only present for a separate cosmetic mesh. GetMesh() remains the gameplay mesh.
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category="Monster")
	TObjectPtr<USkeletalMeshComponent> DisplayMesh;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Monster")
	TSoftClassPtr<class UAnimInstance> RetargetAnimClass;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintPure, Category="Animation")
	virtual class UCharacterAnimationConfig* GetAnimationConfig() const;

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	UWcAscComponent* ASCComponent = nullptr;

	UFUNCTION(BlueprintCallable)
	UWcAscComponent* GetASCComponent() { return ASCComponent; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	UWcAttributeSet* AttributeSet = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageShapeComponent> DamageShapeComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageHitProcessComponent> DamageHitProcessComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UBackForceComponent> BackForceComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="VFX")
	TObjectPtr<class UCharacterVFXComponent> VFXComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="SFX", meta=(DisplayName="角色音效"))
	TObjectPtr<class UCharacterSFXComponent> SFXComponent;

	// 角色音效与特效共用挂点，优先使用显示网格。
	static USceneComponent* FindEffectAttachParent(AActor* Actor, FName SocketName);

	const struct FMonsterTableRow* FindMonsterRow() const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat")
	TObjectPtr<class UDamageCalculateComponent> DamageCaculateComponent;

protected:
	virtual void BeginPlay() override;

private:
	void InitializeMonsterAppearance(const FMonsterTableRow& Row);
};
