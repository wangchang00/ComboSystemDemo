#include "SWcSkillViewport.h"
#include "Application/ThrottleManager.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameAnimationSample/HitSystem/AnimNotifyState_ShapeTrace.h"
#include "SceneManagement.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Styling/AppStyle.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillViewport"

class FWcSkillViewportClient final : public FEditorViewportClient
{
public:
	FWcSkillViewportClient(FPreviewScene* InScene, const TSharedRef<SWcSkillViewport>& InWidget)
		: FEditorViewportClient(nullptr, InScene, InWidget), WidgetOwner(InWidget)
	{
	}

	virtual void Draw(const FSceneView* View, FPrimitiveDrawInterface* PDI) override
	{
		FEditorViewportClient::Draw(View, PDI);
		if (const auto Owner = WidgetOwner.Pin())
		{
			Owner->DrawTrajectory(PDI);
			Owner->DrawShapeTraces(PDI);
		}
	}

private:
	TWeakPtr<SWcSkillViewport> WidgetOwner;
};

void SWcSkillViewport::DrawShapeTraces(FPrimitiveDrawInterface* PDI) const
{
	if (!bShowShapeTraces || !CanPlay() || !PDI || PDI->IsHitTesting()) return;
	// 与 Persona 复用判定体绘制。每次绘制读取当前姿势和组件变换，暂停编辑时也会刷新。
	const bool bTarget = Transition && Transition->Target.IsValid() && Transition->Time >= Transition->Cut;
	const auto* Asset = bTarget ? Transition->Target.Get() : LoadedMontage.Get();
	const float LocalTime = bTarget ? Transition->TargetStart + (Transition->Time - Transition->Cut) * Transition->TargetRate : Position;
	for (const FAnimNotifyEvent& Event : Asset->Notifies)
	{
		if (const auto* Trace = Cast<UAnimNotifyState_ShapeTrace>(Event.NotifyStateClass.Get()))
		{
			Trace->DrawPreviewAtTime(PDI, Mesh, Event, LocalTime);
		}
	}
}

SWcSkillViewport::~SWcSkillViewport()
{
	FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(AssetChangeHandle);
}

void SWcSkillViewport::Construct(const FArguments& Args)
{
	MontageSource = Args._Montage;
	PlayRate = Args._PlayRate;
	ComboTitle = Args._ComboTitle;
	bShowMotionStatus = !ComboTitle.IsSet();
	Scene.SetFloorVisibility(true, /*bDirect=*/true);
	Mesh = NewObject<USkeletalMeshComponent>(GetTransientPackage(), NAME_None, RF_Transient);
	Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Scene.AddComponent(Mesh, FTransform::Identity);
	SEditorViewport::Construct(SEditorViewport::FArguments());
	AssetChangeHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(this, &SWcSkillViewport::OnAssetChanged);
	LoadMontage(MontageSource.Get(nullptr));
}

TSharedRef<FEditorViewportClient> SWcSkillViewport::MakeEditorViewportClient()
{
	auto View = MakeShared<FWcSkillViewportClient>(&Scene, SharedThis(this));
	View->SetViewMode(VMI_Lit);
	View->SetViewRotation(FRotator(-8, -120, 0));
	View->SetFOVAngle(45.f);
	View->ViewFOV = 45.f;
	View->SetRealtime(true);
	// 使用 Persona 的环境光与地面，仅在本视口锁定曝光，避免短动作循环时亮度反复变化。
	View->ExposureSettings.bFixed = true;
	View->ExposureSettings.FixedEV100 = -0.5f;
	View->EngineShowFlags.SetGrid(false);
	View->EngineShowFlags.SetBloom(false);
	View->EngineShowFlags.SetLensFlares(false);
	View->EngineShowFlags.SetMotionBlur(false);
	return View;
}

bool SWcSkillViewport::PlayComboClip(UAnimMontage* Montage, float Rate, FName Section, bool bContinue)
{
	EndTransition();
	ClipSection = Section;
	const int32 Index = IsValid(Montage) && !Section.IsNone() ? Montage->GetSectionIndex(Section) : INDEX_NONE;
	if (!IsValid(Montage) || (!Section.IsNone() && Index == INDEX_NONE) || !(Rate * Montage->RateScale > 0.f))
	{
		MontageSource = nullptr;
		ClipStart = 0.f;
		ClipOrigin = FTransform::Identity;
		LoadMontage(nullptr);
		Message = LOCTEXT("ComboInvalid", "请检查预览蒙太奇、起始 Section 和播放倍率");
		return false;
	}
	ClipOrigin = bContinue ? CurrentMotion : FTransform::Identity;
	ClipStart = Index == INDEX_NONE ? 0.f : Montage->CompositeSections[Index].GetTime();
	PlayRate = Rate;
	MontageSource = TAttribute<UAnimMontage*>::CreateLambda([Weak = TWeakObjectPtr<UAnimMontage>(Montage)] { return Weak.Get(); });
	bLoop = false;
	// 两个不同的节点可能复用同一 GA 和蒙太奇，也必须重新开始采样。
	if (LoadedMontage.Get() != Montage || !CanPlay()) LoadMontage(Montage);
	else
	{
		RefreshRootMotion();
		Seek(ClipStart);
		bPlaying = true;
	}
	return CanPlay() && bPlaying;
}

void SWcSkillViewport::LoadMontage(UAnimMontage* Montage)
{
	bPlaying = false;
	Position = 0.f;
	LoadedMontage = Montage;
	Mesh->SetWorldTransform(FTransform::Identity);
	CurrentMotion = FTransform::Identity;
	bHasRootMotion = false;
	bMotionDirty = false;
	Trajectory.Reset();
	PathLength = 0.0;
	Mesh->SetAnimation(nullptr);
	Mesh->SetSkeletalMesh(nullptr);
	if (!IsValid(Montage))
	{
		Message = LOCTEXT("MissingMontage", "请选择预览蒙太奇");
		return;
	}

	USkeleton* Skeleton = Montage->GetSkeleton();
	if (!Skeleton || Duration() <= 0.f || Montage->SlotAnimTracks.IsEmpty())
	{
		Message = LOCTEXT("InvalidMontage", "蒙太奇缺少骨架或有效动画片段");
		return;
	}

	USkeletalMesh* Model = Montage->GetPreviewMesh();
	if (!Model)
	{
		Model = Skeleton->GetPreviewMesh();
	}
	if (!Model)
	{
		Model = Skeleton->FindCompatibleMesh();
	}
	if (!Model)
	{
		Message = LOCTEXT("MissingMesh", "未找到兼容模型，请在蒙太奇中设置预览网格体");
		return;
	}

	Mesh->SetSkeletalMesh(Model);
	Mesh->SetAnimation(Montage);
	UAnimSingleNodeInstance* Instance = Mesh->GetSingleNodeInstance();
	if (!Instance || Instance->GetAnimationAsset() != Montage)
	{
		Mesh->SetSkeletalMesh(nullptr);
		Message = LOCTEXT("InvalidMesh", "无法在当前模型上预览蒙太奇");
		return;
	}
	Message = FText::GetEmpty();
	// 两种模式都从姿势剥离根运动，位移模式只在组件上应用一次。
	Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
	RefreshRootMotion();
	Seek(EffectiveRate() < 0.f ? Duration() : ClipStart);
	// 自动取景只在视口第一次成功装载模型时执行，换招和重播保留用户镜头。
	if (!bCameraFramed) FocusMesh();
	bPlaying = EffectiveRate() != 0.f;
}

float SWcSkillViewport::Duration() const
{
	return LoadedMontage.IsValid() ? LoadedMontage->GetPlayLength() : 0.f;
}

bool SWcSkillViewport::CanPlay() const
{
	return Mesh && Mesh->GetSkeletalMeshAsset() && Mesh->GetSingleNodeInstance() && Duration() > 0.f;
}

void SWcSkillViewport::ScrubTo(float Time)
{
	bPlaying = false;
	Seek(Time);
}

void SWcSkillViewport::Seek(float Time)
{
	Position = FMath::Clamp(Time, FMath::Min(ClipStart, Duration()), Duration());
	if (!CanPlay()) return;
	ApplyMotion();
	// 仅采样姿势，不推进游戏世界或分发技能通知。
	Mesh->GetSingleNodeInstance()->SetPosition(Position, false);
	Mesh->TickAnimation(0.f, false);
	Mesh->RefreshBoneTransforms();
	if (Transition) SampleTransition();
	Mesh->UpdateBounds();
	Mesh->MarkRenderTransformDirty();
	Mesh->MarkRenderDynamicDataDirty();
	// 图表平移期间 Slate 会限流实时视口。仅为更新过姿势的连招视口请求重绘。
	if (ComboTitle.IsSet() && !FSlateThrottleManager::Get().IsAllowingExpensiveTasks())
	{
		Client->Invalidate(false, false);
	}
}

void SWcSkillViewport::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	SEditorViewport::Tick(Geometry, CurrentTime, DeltaTime);
	UAnimMontage* Montage = MontageSource.Get(nullptr);
	if (Montage != LoadedMontage.Get() || LoadedMontage.IsStale())
	{
		EndTransition();
		LoadMontage(Montage);
		return;
	}
	if (Transition && (!Transition->Target.IsValid() || !CanPlay())) EndTransition();
	if (bMotionDirty) RefreshChangedAssets();
	else if (Position > Duration()) Seek(Duration());
	Advance(DeltaTime);
}

void SWcSkillViewport::RefreshChangedAssets()
{
	if (LoadedMontage.IsValid() && !ClipSection.IsNone())
	{
		const int32 Index = LoadedMontage->GetSectionIndex(ClipSection);
		if (Index == INDEX_NONE)
		{
			PlayComboClip(nullptr, 0.f, NAME_None, false);
			return;
		}
		ClipStart = LoadedMontage->CompositeSections[Index].GetTime();
	}
	if (Transition)
	{
		if (!UpdateTransitionParams(*Transition))
		{
			EndTransition();
			return;
		}
		RefreshTransitionMotion();
		SeekTransition(Transition->Time, bPlaying);
		return;
	}
	RefreshRootMotion();
	Seek(Position);
}

float SWcSkillViewport::EffectiveRate() const
{
	return LoadedMontage.IsValid() ? LoadedMontage->RateScale * PlayRate.Get(1.f) : 0.f;
}

void SWcSkillViewport::Advance(float DeltaTime)
{
	if (!bPlaying || !CanPlay()) return;
	if (Transition)
	{
		const auto& Pair = *Transition;
		float Time = Pair.Time + FMath::Min(DeltaTime, 0.05f);
		if (Pair.bLoop && Time >= Pair.End())
			Time = Pair.Begin() + FMath::Fmod(Time - Pair.Begin(), FMath::Max(KINDA_SMALL_NUMBER, Pair.End() - Pair.Begin()));
		SeekTransition(Time, Pair.bLoop || Time < Pair.Total());
		return;
	}
	const float Rate = EffectiveRate();
	if (Rate == 0.f)
	{
		bPlaying = false;
		return;
	}
	// 时间轴使用蒙太奇本地秒。编辑器卡顿后限制单帧推进量，避免跨过整段短动作。
	const float Next = Position + FMath::Min(DeltaTime, 0.05f) * Rate;
	const bool bReachedEnd = Rate > 0.f ? Next >= Duration() : Next <= 0.f;
	if (bReachedEnd && !bLoop) bPlaying = false;
	float Target = bReachedEnd && bLoop ? FMath::Fmod(Next, Duration()) : Next;
	if (bLoop && Target < 0.f) Target += Duration();
	Seek(Target);
	if (bReachedEnd && !bLoop) OnClipEnded.ExecuteIfBound();
}

FReply SWcSkillViewport::FocusMesh()
{
	if (CanPlay())
	{
		// 动画资源的整体包围盒可能包含位移范围，使用当前姿势取景。
		FBox PoseBounds(ForceInit);
		for (const FTransform& Bone : Mesh->GetComponentSpaceTransforms())
		{
			PoseBounds += Mesh->GetComponentTransform().TransformPosition(Bone.GetLocation());
		}
		Client->FocusViewportOnBox(PoseBounds.IsValid ? PoseBounds.ExpandBy(12.f) : Mesh->Bounds.GetBox(), true);
		bCameraFramed = true;
	}
	return FReply::Handled();
}

void SWcSkillViewport::PopulateViewportOverlays(TSharedRef<SOverlay> Overlay)
{
	SEditorViewport::PopulateViewportOverlays(Overlay);
	Overlay->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(8)
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.01f, 0.014f, 0.02f, 0.78f))
		.Padding(FMargin(8, 4))
		.Visibility_Lambda([this] { return bShowMotionStatus && CanPlay() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(STextBlock).Text(this, &SWcSkillViewport::MotionStatus)
			.ColorAndOpacity(FLinearColor::White)
		]
	];
	Overlay->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
	[
		SNew(STextBlock).Text_Lambda([this] { return Message; })
	];
}

FReply SWcSkillViewport::TogglePlayback()
{
	if (Transition)
	{
		const auto& Pair = *Transition;
		const bool bOutside = Pair.Time < Pair.Begin() || Pair.Time >= Pair.End();
		SeekTransition(!bPlaying && bOutside ? Pair.Begin() : Pair.Time, !bPlaying);
		return FReply::Handled();
	}
	if (!CanPlay() || EffectiveRate() == 0.f) return FReply::Handled();
	if (!bPlaying && EffectiveRate() > 0.f && Position >= Duration()) Seek(0.f);
	if (!bPlaying && EffectiveRate() < 0.f && Position <= 0.f) Seek(Duration());
	bPlaying = !bPlaying;
	return FReply::Handled();
}

TSharedRef<SWidget> SWcSkillViewport::MakePlaybackControls()
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
		[
			SNew(SButton).ContentPadding(FMargin(6, 2)).Text(LOCTEXT("Restart", "重播")).IsEnabled(this, &SWcSkillViewport::CanPlay)
			.OnClicked_Lambda([this] { Seek(EffectiveRate() < 0.f ? Duration() : 0.f); bPlaying = true; return FReply::Handled(); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([this] { return bLoop ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bLoop = State == ECheckBoxState::Checked; })
			[SNew(STextBlock).Text(LOCTEXT("Loop", "循环"))]
		]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(12, 0).VAlign(VAlign_Center)
		[
			SNew(SSlider).IsEnabled(this, &SWcSkillViewport::CanPlay)
			.Value_Lambda([this] { return Duration() > 0.f ? Position / Duration() : 0.f; })
			.OnValueChanged_Lambda([this](float Value) { ScrubTo(Value * Duration()); })
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
		[
			SNew(STextBlock).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("%.3f / %.3f s   ×%.2f"), Position, Duration(), EffectiveRate())); })
		];
}

#undef LOCTEXT_NAMESPACE
