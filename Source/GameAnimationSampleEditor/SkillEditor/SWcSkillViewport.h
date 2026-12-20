#pragma once

#include "SEditorViewport.h"
#include "AdvancedPreviewScene.h"

class UAnimMontage;
class USkeletalMeshComponent;

// 时间轴使用实际播放秒数，采样时才换算为两段蒙太奇各自的本地时间。
struct FWcTransitionPreview
{
	TWeakObjectPtr<UAnimMontage> Target;
	FName TargetSection;
	float TargetPlayRate = 1.f;
	float SourceRate = 1.f;
	float TargetRate = 1.f;
	float TargetStart = 0.f;
	float SourceLength = 0.f;
	float TargetLength = 0.f;
	float Cut = 0.f;
	float Blend = 0.f;
	float Time = 0.f;
	bool bLoop = true;
	bool bSourceRoot = false;
	bool bTargetRoot = false;
	TArray<FTransform> Motion;
	float Total() const { return Cut + TargetLength; }
	float Begin() const { return bLoop ? FMath::Max(0.f, Cut - 0.4f) : 0.f; }
	float End() const { return bLoop ? FMath::Min(Total(), Cut + Blend + 0.4f) : Total(); }
	float Alpha(float At) const
	{
		return Blend > 0.f ? FMath::SmoothStep(Cut, Cut + Blend, At) : (At >= Cut ? 1.f : 0.f);
	}
};

class SWcSkillViewport : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SWcSkillViewport) : _PlayRate(1.f) {}
		SLATE_ATTRIBUTE(UAnimMontage*, Montage)
		SLATE_ATTRIBUTE(float, PlayRate)
		SLATE_ATTRIBUTE(FText, ComboTitle)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SWcSkillViewport() override;
	UAnimMontage* GetMontage() const { return LoadedMontage.Get(); }
	float GetPosition() const { return Position; }
	void ScrubTo(float Time);
	FReply TogglePlayback();
	bool PlayComboClip(UAnimMontage* Montage, float Rate, FName Section, bool bContinue);
	bool BeginTransition(UAnimMontage* Target, float Rate, FName Section, float Cut, float Blend, bool bLoop);
	void EndTransition();
	void SetTransitionTiming(float Cut, float Blend);
	void SeekTransition(float Time, bool bPlay);
	FWcTransitionPreview* GetTransition() const { return Transition.Get(); }
	bool CanPlay() const;
	float Duration() const;
	float GetClipStart() const { return ClipStart; }
	FSimpleDelegate OnClipEnded;
	bool IsPlaying() const { return bPlaying; }
	TSharedRef<SWidget> MakePlaybackControls();
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;

protected:
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual TSharedPtr<SWidget> BuildViewportToolbar() override;
	virtual void PopulateViewportOverlays(TSharedRef<SOverlay> Overlay) override;

private:
	friend class FWcSkillViewportTest;
	friend class FWcSkillViewportClient;
	void OnAssetChanged(UObject* Object, FPropertyChangedEvent& Change);
	void RefreshRootMotion();
	FTransform ExtractMotion(float Time) const;
	void ApplyMotion();
	void SetDisplacement(bool bEnabled);
	void DrawTrajectory(FPrimitiveDrawInterface* PDI) const;
	void DrawShapeTraces(FPrimitiveDrawInterface* PDI) const;
	FText MotionStatus() const;
	FReply FocusTrajectory();
	TSharedRef<SWidget> MakeDisplayMenu();
	void LoadMontage(UAnimMontage* Montage);
	void Seek(float Time);
	void Advance(float DeltaTime);
	void RefreshTransitionMotion();
	bool UpdateTransitionParams(FWcTransitionPreview& Pair) const;
	void RefreshChangedAssets();
	FTransform TransitionMotionAt(float Time) const;
	void SampleTransition();
	TUniquePtr<FWcTransitionPreview> Transition;
	USkeletalMeshComponent* TargetMesh = nullptr;
	float EffectiveRate() const;
	FReply FocusMesh();
	FTransform ClipOrigin = FTransform::Identity;
	float ClipStart = 0.f;
	FName ClipSection;

	FAdvancedPreviewScene Scene{FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false)};
	USkeletalMeshComponent* Mesh = nullptr;
	TAttribute<UAnimMontage*> MontageSource;
	TAttribute<float> PlayRate;
	TAttribute<FText> ComboTitle;
	bool bCameraFramed = false;
	bool bShowMotionStatus = true;
	TWeakObjectPtr<UAnimMontage> LoadedMontage;
	FText Message;
	float Position = 0.f;
	bool bPlaying = false;
	bool bLoop = true;
	bool bDisplacement = true;
	bool bShowTrajectory = true;
	bool bShowShapeTraces = true;
	bool bHasRootMotion = false;
	bool bMotionDirty = false;
	FTransform CurrentMotion = FTransform::Identity;
	TArray<FVector> Trajectory;
	double PathLength = 0.0;
	FDelegateHandle AssetChangeHandle;
};
