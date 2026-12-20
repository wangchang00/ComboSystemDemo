#include "SWcSkillViewport.h"

#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "SceneManagement.h"
#include "Styling/AppStyle.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "WcSkillRootMotion"

void SWcSkillViewport::OnAssetChanged(UObject* Object, FPropertyChangedEvent&)
{
	const UAnimMontage* Montage = LoadedMontage.Get();
	if (!Montage || bMotionDirty) return;
	if (Object == Montage || (Transition && Object == Transition->Target.Get()))
	{
		bMotionDirty = true;
	}
	else if (Object && Object->IsA<UAnimSequenceBase>())
	{
		const auto UsesSequence = [Object](const UAnimMontage* Clip)
		{
			return Clip && !Clip->SlotAnimTracks.IsEmpty() && Clip->SlotAnimTracks[0].AnimTrack.AnimSegments.ContainsByPredicate(
				[Object](const FAnimSegment& Segment) { return Segment.GetAnimReference().Get() == Object; });
		};
		bMotionDirty = UsesSequence(Montage) || (Transition && UsesSequence(Transition->Target.Get()));
	}
}

FTransform SWcSkillViewport::ExtractMotion(float Time) const
{
	if (!bHasRootMotion || !LoadedMontage.IsValid() || Time <= ClipStart) return ClipOrigin;
	// 从蒙太奇起点直接求当前变换，拖动、倒放和循环均不依赖上一帧。
	const float End = FMath::Min(Time, Duration());
	FTransform Motion = LoadedMontage->ExtractRootMotionFromTrackRange(ClipStart, End, FAnimExtractContext(double(End), true));
	Motion.SetScale3D(FVector::OneVector);
	return Motion * ClipOrigin;
}

void SWcSkillViewport::RefreshRootMotion()
{
	if (Transition) { RefreshTransitionMotion(); return; }
	bMotionDirty = false;
	Trajectory.Reset();
	PathLength = 0.0;
	const auto* Montage = LoadedMontage.Get();
	bHasRootMotion = CanPlay() && !Montage->SlotAnimTracks.IsEmpty() &&
		Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.ContainsByPredicate([](const FAnimSegment& Segment)
		{
			const UAnimSequenceBase* Anim = Segment.GetAnimReference().Get();
			return Segment.IsValid() && Anim && Anim->HasRootMotion();
		});
	if (!bHasRootMotion || !bShowTrajectory || ClipStart >= Duration()) return;

	// 缓存仅用于绘制，长动画限制采样数量，不影响实际姿势或位移精度。
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Duration() * 60.f), 1, 1200);
	Trajectory.Reserve(Steps + 1);
	Trajectory.Add(ClipOrigin.GetLocation());
	for (int32 Index = 1; Index <= Steps; ++Index)
	{
		const FVector Point = ExtractMotion(FMath::Lerp(ClipStart, Duration(), float(Index) / Steps)).GetLocation();
		PathLength += FVector::Distance(Trajectory.Last(), Point);
		Trajectory.Add(Point);
	}
}

void SWcSkillViewport::ApplyMotion()
{
	CurrentMotion = Transition ? TransitionMotionAt(Transition->Time) : ExtractMotion(Position);
	Mesh->SetWorldTransform(bDisplacement ? CurrentMotion : FTransform::Identity,
		false, nullptr, ETeleportType::TeleportPhysics);
}

void SWcSkillViewport::SetDisplacement(bool bEnabled)
{
	bDisplacement = bEnabled;
	ApplyMotion();
	if (CanPlay())
	{
		Mesh->UpdateBounds();
		Mesh->MarkRenderTransformDirty();
		Client->Invalidate();
	}
}

void SWcSkillViewport::DrawTrajectory(FPrimitiveDrawInterface* PDI) const
{
	if (!bShowTrajectory || Trajectory.Num() < 2 || !CanPlay() || PDI->IsHitTesting()) return;

	const FLinearColor Past(0.03f, 0.8f, 1.f);
	const FLinearColor Future(0.36f, 0.43f, 0.53f);
	const FVector Current = CurrentMotion.GetLocation();
	auto Line = [PDI](const FVector& From, const FVector& To, const FLinearColor& Color)
	{
		if (!From.Equals(To, 0.001))
			PDI->DrawLine(From, To, Color, SDPG_Foreground, 2.f, 0.f, true);
	};
	const float Cursor = (Transition ? Transition->Time / Transition->Total() : (Position - ClipStart) / (Duration() - ClipStart)) * (Trajectory.Num() - 1);
	for (int32 Index = 1; Index < Trajectory.Num(); ++Index)
	{
		if (Index - 1 < Cursor && Index > Cursor)
		{
			Line(Trajectory[Index - 1], Current, Past);
			Line(Current, Trajectory[Index], Future);
		}
		else
		{
			Line(Trajectory[Index - 1], Trajectory[Index], Index <= Cursor ? Past : Future);
		}
	}
	PDI->DrawPoint(Trajectory[0], FLinearColor::Green, 10.f, SDPG_Foreground);
	PDI->DrawPoint(Trajectory.Last(), FLinearColor::Red, 10.f, SDPG_Foreground);
	PDI->DrawPoint(Current, FLinearColor::Yellow, 8.f, SDPG_Foreground);
}

FReply SWcSkillViewport::FocusTrajectory()
{
	if (!Trajectory.IsEmpty() && CanPlay())
	{
		FBox Bounds(Trajectory);
		const FBox MeshBox = Mesh->Bounds.GetBox().ShiftBy(-Mesh->GetComponentLocation());
		Bounds.Min += MeshBox.Min;
		Bounds.Max += MeshBox.Max;
		Client->FocusViewportOnBox(Bounds.ExpandBy(10.f), true);
	}
	return FReply::Handled();
}

FText SWcSkillViewport::MotionStatus() const
{
	if (!CanPlay()) return FText::GetEmpty();
	if (!bHasRootMotion) return LOCTEXT("NoRoot", "首个 Slot 的动画未启用 Root Motion");
	const FVector Delta = CurrentMotion.GetLocation();
	FString Label = FString::Printf(TEXT("X %.1f   Y %.1f   Z %.1f cm   |   %.1f°"),
		Delta.X, Delta.Y, Delta.Z, CurrentMotion.Rotator().Yaw);
	if (bShowTrajectory) Label += FString::Printf(TEXT("   |   全程 %.1f cm"), PathLength);
	return FText::FromString(Label);
}

TSharedRef<SWidget> SWcSkillViewport::MakeDisplayMenu()
{
	FMenuBuilder Menu(false, nullptr);
	auto Toggle = [&](FText Title, FText Tip, bool SWcSkillViewport::*Flag, bool bNeedsMotion)
	{
		Menu.AddMenuEntry(Title, Tip, FSlateIcon(), FUIAction(
			FExecuteAction::CreateSPLambda(this, [this, Flag]
			{
				const bool bEnable = !(this->*Flag);
				if (Flag == &SWcSkillViewport::bDisplacement) SetDisplacement(bEnable);
				else
				{
					this->*Flag = bEnable;
					if (Flag == &SWcSkillViewport::bShowTrajectory) RefreshRootMotion();
					Client->Invalidate();
				}
			}),
			FCanExecuteAction::CreateSPLambda(this, [this, bNeedsMotion] { return !bNeedsMotion || bHasRootMotion; }),
			FIsActionChecked::CreateSPLambda(this, [this, Flag] { return this->*Flag; })),
			NAME_None, EUserInterfaceActionType::ToggleButton);
	};
	Toggle(LOCTEXT("MoveOption", "实际位移"), LOCTEXT("MoveHint", "关闭后原地播放"), &SWcSkillViewport::bDisplacement, true);
	Toggle(LOCTEXT("PathOption", "位移轨迹"), LOCTEXT("PathHint", "显示当前动作的移动路径"), &SWcSkillViewport::bShowTrajectory, true);
	Toggle(LOCTEXT("ShapeOption", "攻击判定"), LOCTEXT("ShapeHint", "显示当前帧的 ShapeTrace 判定范围"), &SWcSkillViewport::bShowShapeTraces, false);
	Toggle(LOCTEXT("StatsOption", "位移数据"), LOCTEXT("StatsHint", "显示坐标、转角和路径长度"), &SWcSkillViewport::bShowMotionStatus, false);
	return Menu.MakeWidget();
}

TSharedPtr<SWidget> SWcSkillViewport::BuildViewportToolbar()
{
	if (ComboTitle.IsSet())
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(4, 4)
			[
				SNew(STextBlock).Text(ComboTitle).ToolTipText(ComboTitle)
				.Font(FAppStyle::GetFontStyle("BoldFont")).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton).ContentPadding(FMargin(5, 3)).Text(LOCTEXT("Focus", "聚焦角色"))
				.ToolTipText(LOCTEXT("FrameCharacter", "将镜头对准角色当前位置"))
				.IsEnabled(this, &SWcSkillViewport::CanPlay).OnClicked(this, &SWcSkillViewport::FocusMesh)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)
			[
				SNew(SButton).ContentPadding(FMargin(5, 3)).Text(LOCTEXT("FocusPath", "聚焦轨迹"))
				.ToolTipText(LOCTEXT("FramePath", "将当前动作的整段路径放入画面，需开启位移轨迹"))
				.IsEnabled_Lambda([this] { return !Trajectory.IsEmpty(); })
				.OnClicked(this, &SWcSkillViewport::FocusTrajectory)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SComboButton).OnGetMenuContent(this, &SWcSkillViewport::MakeDisplayMenu)
				.ToolTipText(LOCTEXT("PreviewOptions", "实际位移、轨迹、攻击判定和位移数据"))
				.ButtonContent()[SNew(STextBlock).Text(LOCTEXT("Show", "显示"))]
			];
	}
	auto MotionMode = [this](bool bMove, FText Label)
	{
		return SNew(SCheckBox).Style(FAppStyle::Get(), "ToggleButtonCheckbox")
			.IsEnabled_Lambda([this] { return bHasRootMotion; })
			.IsChecked_Lambda([this, bMove]
			{
				return (bHasRootMotion && bDisplacement) == bMove ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
			})
			.OnCheckStateChanged_Lambda([this, bMove](ECheckBoxState) { SetDisplacement(bMove); })
			.ToolTipText(bMove ? LOCTEXT("MoveTip", "应用根位移和旋转，每轮从原点重新开始。") : LOCTEXT("StillTip", "固定角色位置，便于检查姿势和攻击判定。"))
			[SNew(STextBlock).Text(Label)];
	};
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[MotionMode(false, LOCTEXT("InPlace", "原地"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[MotionMode(true, LOCTEXT("Motion", "实际位移"))]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0)
			[
				SNew(SCheckBox)
				.IsEnabled_Lambda([this] { return bHasRootMotion; })
				.IsChecked_Lambda([this] { return bHasRootMotion && bShowTrajectory ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					bShowTrajectory = State == ECheckBoxState::Checked;
					RefreshRootMotion();
					Client->Invalidate();
				})
				.ToolTipText(LOCTEXT("PathTip", "绿色起点，红色终点，黄色当前位置。蓝色为已走路径，灰色为剩余路径。"))
				[SNew(STextBlock).Text(LOCTEXT("Path", "轨迹"))]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this] { return bShowShapeTraces ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					bShowShapeTraces = State == ECheckBoxState::Checked;
					Client->Invalidate();
				})
				.ToolTipText(LOCTEXT("ShapesTip", "显示当前时间处于激活区间的 ShapeTrace 判定体，不执行伤害检测。"))
				[SNew(STextBlock).Text(LOCTEXT("Shapes", "攻击判定"))]
			]
			+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).Padding(0, 0, 4, 0)
			[
				SNew(SButton).ContentPadding(FMargin(6, 2)).Text(LOCTEXT("Focus", "聚焦角色"))
				.ToolTipText(LOCTEXT("FocusTip", "将角色置于视口中心"))
				.IsEnabled(this, &SWcSkillViewport::CanPlay)
				.OnClicked(this, &SWcSkillViewport::FocusMesh)
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SButton).ContentPadding(FMargin(6, 2)).Text(LOCTEXT("FocusPath", "聚焦轨迹"))
				.ToolTipText(LOCTEXT("Values", "调整镜头以显示完整位移轨迹。需要开启轨迹显示。"))
				.IsEnabled_Lambda([this] { return !Trajectory.IsEmpty(); })
				.OnClicked(this, &SWcSkillViewport::FocusTrajectory)
			]
		];
}

#undef LOCTEXT_NAMESPACE
