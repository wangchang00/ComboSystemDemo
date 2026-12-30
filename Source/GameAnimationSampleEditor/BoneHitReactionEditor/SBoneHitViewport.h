#pragma once

#include "AdvancedPreviewScene.h"
#include "BoneHitReactionPreview.h"
#include "SEditorViewport.h"

class SBoneHitViewport final : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SBoneHitViewport) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void SetBasePose(const UWcBoneHitReactionConfig& Config);
	USkeletalMesh* GetModel() const;
	float GetAnimLength() const { return AnimLength; }
	const FString& GetPoseMessage() const { return PoseMessage; }
	void Highlight(const TArray<FName>& Names) { Selected.Reset(); Selected.Append(Names); RefreshViewport(); }
	void RefreshViewport();
	bool bShowBones = false;
	DECLARE_DELEGATE_RetVal_TwoParams(bool, FPickHit, FName, FVector);
	DECLARE_DELEGATE_OneParam(FDirectionChanged, FVector);
	FPickHit OnPick;
	FDirectionChanged OnDirection;
	bool Pick(const FVector& Origin, const FVector& Ray);
	void SetContact(FName Name = NAME_None, FVector Local = FVector::ZeroVector);
	bool HasContact() const { return !ContactBone.IsNone(); }
	FText HitStatus() const;
	FText ContactLabel() const;
	bool HasPickWarning() const { return !PickMessage.IsEmpty(); }
	void DrawOverlay(const FSceneView& View, FCanvas& Canvas);
	bool bShowPoint = true;
	bool bShowDirection = true;
	bool bShowLevers = false;
	bool bShowAxes = false;
	bool bShowAngles = false;
	bool bShowAffected = true;
	bool bShowInheritance = false;
	bool bShowPosition = false;
	void UpdateHit(const UWcBoneHitReactionConfig& Config, int32 Index, FName Bone, FVector Force, EHitImpact Impact);
	void Scrub(double Seconds);
	void HoldPeak(FName Bone = NAME_None);
	void TogglePlay();
	void ShowOriginal(bool bShow);
	void Frame();
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	const FWcBoneHitPreview& GetPreview() const { return Preview; }
	bool IsPlaying() const { return bPlaying; }
	bool IsTracking(FName Bone) const { return bHold && PeakBone == Bone; }
	bool bLoop = true;
	float Rate = 1.f;

private:
	friend class FWcBoneHitEditorTest;
	struct FHitOverlay;
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
	FVector DragDirection(FVector2D Delta) const;
	void Seek(double Seconds);
	FAdvancedPreviewScene Scene{FPreviewScene::ConstructionValues().SetCreatePhysicsScene(true).ShouldSimulatePhysics(false)};
	USkeletalMeshComponent* Source = nullptr;
	UPoseableMeshComponent* Result = nullptr;
	TStrongObjectPtr<class UMaterialInstanceDynamic> Ghost;
	TSet<FName> Selected;
	FName ContactBone;
	FVector LocalContact = FVector::ZeroVector;
	FVector Point = FVector::ZeroVector;
	FVector ForceDirection = -FVector::RightVector;
	bool bValidPoint = false;
	FString PickMessage;
	TOptional<FVector2D> HandleUV;
	bool bDragging = false;
	FVector2D DragStart = FVector2D::ZeroVector;
	FVector DragSource = FVector::ZeroVector;
	FRotator DragCamera = FRotator::ZeroRotator;
	FString PoseMessage;
	float AnimLength = 0.f;
	float SampleTime = -1.f;
	TWeakObjectPtr<class UAnimSequence> BaseAnimation;
	FWcBoneHitPreview Preview;
	bool bPlaying = false;
	bool bFramed = false;
	bool bHold = true;
	FName PeakBone;
};
