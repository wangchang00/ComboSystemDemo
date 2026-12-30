#include "SBoneHitViewport.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionConfig.h"
#include "SceneManagement.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/Material.h"

class FWcHitViewportClient final : public FEditorViewportClient
{
public:
	FWcHitViewportClient(FPreviewScene* Scene, const TSharedRef<SBoneHitViewport>& Widget)
		: FEditorViewportClient(nullptr, Scene, Widget), OwnerWidget(Widget) {}
	virtual void DrawCanvas(FViewport& InViewport, FSceneView& View, FCanvas& Canvas) override
	{
		FEditorViewportClient::DrawCanvas(InViewport, View, Canvas);
		if (auto Owner = OwnerWidget.Pin()) Owner->DrawOverlay(View, Canvas);
	}
	virtual bool InputKey(const FInputKeyEventArgs& EventArgs) override
	{
		// 只在视口拥有焦点时处理快捷键，避免拦截搜索框、数值输入和编辑器组合键。
		if (EventArgs.Event == IE_Pressed && !IsAltPressed() && !IsCtrlPressed() && !IsShiftPressed())
		{
			if (const auto Owner = OwnerWidget.Pin())
			{
				if (EventArgs.Key == EKeys::SpaceBar) { Owner->TogglePlay(); return true; }
				if (EventArgs.Key == EKeys::Home) { Owner->HoldPeak(); return true; }
				if (EventArgs.Key == EKeys::F) { Owner->Frame(); return true; }
			}
		}
		return FEditorViewportClient::InputKey(EventArgs);
	}
	virtual void ProcessClick(FSceneView& View, HHitProxy* Proxy, FKey Key, EInputEvent Event, uint32 X, uint32 Y) override
	{
		if (Key == EKeys::LeftMouseButton && !IsAltPressed() && !IsCtrlPressed() && !IsShiftPressed())
		{
			if (auto Owner = OwnerWidget.Pin())
			{
				const FViewportCursorLocation Ray(&View, this, X, Y);
				Owner->Pick(Ray.GetOrigin(), Ray.GetDirection());
				return;
			}
		}
		FEditorViewportClient::ProcessClick(View, Proxy, Key, Event, X, Y);
	}
private:
	TWeakPtr<SBoneHitViewport> OwnerWidget;
};

void SBoneHitViewport::Construct(const FArguments& Args)
{
	Scene.SetFloorVisibility(true, true);
	Scene.SetEnvironmentVisibility(false, true);
	SEditorViewport::Construct(SEditorViewport::FArguments());
	Source = NewObject<USkeletalMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Source->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Source->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Source->SetGenerateOverlapEvents(false);
	Source->SetCastShadow(false);
	Source->SetForcedLOD(1);
	Scene.AddComponent(Source, FTransform::Identity);
	Source->SetComponentTickEnabled(false);
	Source->SetVisibility(false);
	if (auto* Material = LoadObject<UMaterial>(nullptr, TEXT("/Engine/EngineDebugMaterials/M_SimpleUnlitTranslucent.M_SimpleUnlitTranslucent")))
	{
		// Usage flags for skeletal meshes must never dirty an engine material.
		if (!Material->GetUsageByFlag(MATUSAGE_SkeletalMesh))
		{
			Material = DuplicateObject<UMaterial>(Material, GetTransientPackage());
			Material->ClearFlags(RF_Public | RF_Standalone);
			Material->SetFlags(RF_Transient);
			Material->SetUsageByFlag(MATUSAGE_SkeletalMesh, true);
			Material->PostEditChange();
		}
		Ghost.Reset(UMaterialInstanceDynamic::Create(Material, Source));
		Ghost->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.12f, 0.72f, 1.f, 0.18f));
	}

	Result = NewObject<UPoseableMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Result->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Result->SetForcedLOD(1);
	Scene.AddComponent(Result, FTransform::Identity);
}

USkeletalMesh* SBoneHitViewport::GetModel() const
{
	return Source->GetSkeletalMeshAsset();
}

void SBoneHitViewport::SetBasePose(const UWcBoneHitReactionConfig& Config)
{
	const auto& MeshRef = Config.PreviewMesh.IsNull() ? GetDefault<UWcBoneHitReactionConfig>()->PreviewMesh : Config.PreviewMesh;
	auto* Model = MeshRef.LoadSynchronous();
	if (Model && (!Model->GetSkeleton() || Model->GetRefSkeleton().GetNum() == 0)) Model = nullptr;
	const bool bChanged = GetModel() != Model;
	if (bChanged)
	{
		Source->SetAnimation(nullptr);
		Source->EmptyOverrideMaterials();
		Source->SetSkeletalMesh(Model);
		if (Model && Source->GetPhysicsAsset()) Source->SetAllBodiesSimulatePhysics(false);
		// A different skeleton can have the same bone count. Recreate the pose container too.
		Result->SetSkinnedAssetAndUpdate(nullptr);
		Result->SetSkinnedAssetAndUpdate(Model);
		if (Ghost.IsValid())
		{
			for (int32 Slot = 0; Slot < Source->GetNumMaterials(); ++Slot) Source->SetMaterial(Slot, Ghost.Get());
		}
		bFramed = false;
		Selected.Reset();
		SetContact();
	}
	PoseMessage.Reset();
	AnimLength = 0.f;
	if (!Model)
	{
		PoseMessage = TEXT("预览模型无效或缺少骨架");
		return;
	}
	auto* Animation = Config.PreviewAnimation.LoadSynchronous();
	if (Animation && (!Animation->GetSkeleton() || !Model->GetSkeleton()->IsCompatibleForRuntime(Animation->GetSkeleton())))
	{
		Animation = nullptr;
		PoseMessage = TEXT("动画与模型骨架不兼容，使用参考姿势");
	}
	else if (!Animation)
	{
		PoseMessage = Config.PreviewAnimation.IsNull() ? TEXT("使用参考姿势") : TEXT("无法加载动画，使用参考姿势");
	}
	AnimLength = Animation ? Animation->GetPlayLength() : 0.f;
	const float Time = FMath::Clamp(Config.PreviewTime, 0.f, AnimLength);
	if (!bChanged && Animation == BaseAnimation.Get() && SampleTime == Time) return;
	Source->SetForceRefPose(!Animation);
	if (bChanged || Animation != BaseAnimation.Get()) Source->SetAnimation(Animation);
	if (Animation) Source->SetPosition(Time, false);
	Source->TickAnimation(0.f, false);
	Source->RefreshBoneTransforms();
	BaseAnimation = Animation;
	SampleTime = Time;
}

void SBoneHitViewport::RefreshViewport()
{
	// Slate may throttle realtime rendering while a control is being dragged.
	Client->Invalidate(false, false);
	Invalidate();
}

TSharedRef<FEditorViewportClient> SBoneHitViewport::MakeEditorViewportClient()
{
	auto View = MakeShared<FWcHitViewportClient>(&Scene, SharedThis(this));
	View->SetRealtime(true);
	View->SetViewMode(VMI_Lit);
	View->SetFOVAngle(40.f);
	View->ViewFOV = 40.f;
	View->ExposureSettings.bFixed = true;
	View->ExposureSettings.FixedEV100 = -0.5f;
	View->EngineShowFlags.SetGrid(false);
	View->EngineShowFlags.SetMotionBlur(false);
	View->EngineShowFlags.SetBloom(false);
	View->EngineShowFlags.SetLensFlares(false);
	return View;
}

void SBoneHitViewport::Frame()
{
	Client->SetViewRotation(FRotator(-6, -115, 0));
	if (!GetModel()) return;
	const auto Box = Source->Bounds.GetBox();
	const double Radius = FMath::Max3(Box.GetExtent().X, Box.GetExtent().Y, Box.GetExtent().Z) * 1.29;
	const FVector Half(0., 0., Radius);
	Client->FocusViewportOnBox(FBox(Box.GetCenter() - Half, Box.GetCenter() + Half), true);
	RefreshViewport();
}

void SBoneHitViewport::UpdateHit(const UWcBoneHitReactionConfig& Config, int32 Index, FName Bone, FVector Force, EHitImpact Impact)
{
	bValidPoint = false;
	HandleUV.Reset();
	if (!GetModel())
	{
		Preview = {};
		bPlaying = false;
		return;
	}
	if (ContactBone != Bone) SetContact();
	const int32 Id = Source->GetBoneIndex(Bone);
	bValidPoint = Id != INDEX_NONE;
	Point = bValidPoint ? Source->GetBoneTransform(Id).TransformPosition(LocalContact) : FVector::ZeroVector;
	if (!ForceDirection.Equals(Force)) PickMessage.Reset();
	ForceDirection = Force.GetSafeNormal();
	const double Seconds = Preview.Position;
	Preview.Build(*Source, Config, Index, Bone, Point, ForceDirection, Impact);
	if (Preview.Duration <= 0.) bPlaying = false;
	if (bHold) HoldPeak(PeakBone);
	else Seek(Seconds);
}

void SBoneHitViewport::Seek(double Seconds)
{
	if (GetModel() && Result) Preview.Seek(Seconds, *Source, *Result);
	RefreshViewport();
}

void SBoneHitViewport::Scrub(double Seconds)
{
	bPlaying = bHold = false;
	Seek(Seconds);
}

void SBoneHitViewport::HoldPeak(FName Bone)
{
	bPlaying = false;
	bHold = true;
	PeakBone = Bone;
	const auto* Row = Preview.Readings.FindByPredicate([Bone](const auto& R) { return R.Bone == Bone && R.Peak > 0.; });
	if (!Row) PeakBone = NAME_None;
	Seek(Row ? Row->PeakTime : Preview.PeakTime);
}

void SBoneHitViewport::TogglePlay()
{
	if (Preview.Duration <= 0.) return;
	if (!bPlaying && (bHold || Preview.Position >= Preview.Duration)) Seek(0.);
	bHold = false;
	bPlaying = !bPlaying;
}

void SBoneHitViewport::ShowOriginal(bool bShow)
{
	if (Source) Source->SetVisibility(bShow);
	RefreshViewport();
}

void SBoneHitViewport::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	SEditorViewport::Tick(Geometry, CurrentTime, DeltaTime);
	if (!bFramed && Client->Viewport && Client->Viewport->GetSizeXY().Y > 1)
	{
		Frame();
		bFramed = true;
	}
	if (!bPlaying || Preview.Duration <= 0.) return;
	double Next = Preview.Position + DeltaTime * Rate;
	if (Next >= Preview.Duration)
	{
		if (bLoop) Next = FMath::Fmod(Next, Preview.Duration);
		else bPlaying = false;
	}
	Seek(Next);
}
