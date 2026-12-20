#include "SWcSkillViewport.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "SWcSkillTimeline.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimNotifies/AnimNotify_PlaySound.h"
#include "GameAnimationSample/ComboSystem/Notify/AnimNotify_BlockNode.h"
#include "GameAnimationSample/HitSystem/AnimNotifyState_ShapeTrace.h"
#include "SceneManagement.h"
#include "IDetailsView.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Application/ThrottleManager.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SEditableText.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcSkillViewportTest, "GameAnimationSample.SkillEditor.MontagePreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcSkillViewportTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Montage = LoadObject<UAnimMontage>(nullptr,
		TEXT("/Game/Grruzam_Fighter_Pack/Animations/Fighter/2_Attacks/1__3Combos/Root/Anim_Fighter_Attack_3combo_1_Root_Montage.Anim_Fighter_Attack_3combo_1_Root_Montage"));
	if (!TestNotNull(TEXT("Attack montage"), Montage)) return false;

	Montage = DuplicateObject<UAnimMontage>(Montage, GetTransientPackage());
	Montage->RateScale = 0.5f;
	auto View = SNew(SWcSkillViewport).Montage(Montage).PlayRate(1.5f);
	if (!TestTrue(TEXT("Preview can play"), View->CanPlay())) return false;
	View->Advance(0.02f);
	TestTrue(TEXT("Montage and ability rates combine"), FMath::IsNearlyEqual(View->GetPosition(), 0.015f));
	View->Advance(0.25f);
	TestTrue(TEXT("Long frame is limited"), FMath::IsNearlyEqual(View->GetPosition(), 0.0525f));
	View->Seek(0.f);
	const TArray<FTransform> Start = View->Mesh->GetComponentSpaceTransforms();
	auto Timeline = SNew(SWcSkillTimeline).Viewport(View);
	Timeline->RefreshTracks(Montage);
	const auto Toolbar = Timeline->MakeToolbar();
	const float Step = 1.f / Timeline->FramesPerSecond();
	Timeline->JumpTo(Step * 1.2f);
	Timeline->StepFrame(1);
	TestEqual(TEXT("Next frame from between frames"), View->GetPosition(), 2.f * Step, 1.e-6f);
	Timeline->StepFrame(-1);
	TestEqual(TEXT("Back one frame"), View->GetPosition(), Step, 1.e-6f);
	Timeline->JumpTo(0.f);
	Timeline->StepFrame(-1);
	TestEqual(TEXT("Clamp start"), View->GetPosition(), 0.f);
	Timeline->JumpTo(View->Duration());
	Timeline->StepFrame(1);
	TestEqual(TEXT("Clamp end"), View->GetPosition(), View->Duration());
	Timeline->bSnap = true;
	TestEqual(TEXT("Snap to nearest frame"), Timeline->Snap(1.6f * Step), 2.f * Step, 1.e-6f);
	Timeline->bSnap = false;
	int32 ExpectedItems = Montage->GetNumSections() + Montage->Notifies.Num();
	for (const auto& Slot : Montage->SlotAnimTracks)
	{
		ExpectedItems += Slot.AnimTrack.AnimSegments.Num();
	}
	TestEqual(TEXT("All sections, segments and montage notifies"), Timeline->Items.Num(), ExpectedItems);
	const float Left = SWcSkillTimeline::LabelWidth;
	{
		// 仅构造显示项，确保拥挤标签分行不会修改真实轨道。
		using EKind = SWcSkillTimeline::EKind;
		const int32 Row = Timeline->NotifyBase;
		const float End = Timeline->Length;
		Timeline->Items.Reset();
		Timeline->Items.Add({EKind::State, Row, End * 0.2f, End * 0.21f, TEXT("攻击判定"), FGuid::NewGuid()});
		Timeline->Items.Add({EKind::Notify, Row, End * 0.205f, End * 0.205f, TEXT("音效"), FGuid::NewGuid()});
		Timeline->Items.Add({EKind::Notify, Row, End, End, TEXT("末帧通知"), FGuid::NewGuid()});
		Timeline->LayoutItems(Left + 600.f);
		const auto& State = Timeline->Items[0];
		const auto& Point = Timeline->Items[1];
		const auto& Last = Timeline->Items[2];
		TestTrue(TEXT("Overlapping labels use separate lanes"), State.Lane != Point.Lane);
		TestEqual(TEXT("Lane maps to source track"), Timeline->RowAt((Point.Lane + 1.5f) * SWcSkillTimeline::RowHeight), Row);
		TestTrue(TEXT("External caption on short state"), State.LabelX > Left + 126.f);
		TestTrue(TEXT("End caption flips left"), Last.LabelEnd < Left + 600.f);
		for (const auto& Item : Timeline->Items)
		{
			TestTrue(TEXT("Visible caption selects its own notify"), Item.LabelEnd > Item.LabelX &&
				Timeline->HitNotify(Item.Lane, (Item.LabelX + Item.LabelEnd) * 0.5f) == &Item);
		}
		Timeline->RefreshTracks(Montage);
	}
	Timeline->Scrub(Left + 400.f, Left + 1000.f);
	TestFalse(TEXT("Scrub pauses playback"), View->bPlaying);
	TestTrue(TEXT("Scrub updates preview position"), FMath::IsNearlyEqual(View->GetPosition(), View->Duration() * 0.4f));
	Timeline->Zoom = 2.f;
	Timeline->Offset = View->Duration() * 0.25f;
	TestTrue(TEXT("Zoomed midpoint"), FMath::IsNearlyEqual(Timeline->TimeAt(Left + 500.f, Left + 1000.f), View->Duration() * 0.5f));
	const auto& Pose = View->Mesh->GetComponentSpaceTransforms();
	bool bChanged = false;
	for (int32 Index = 0; Index < FMath::Min(Start.Num(), Pose.Num()); ++Index)
	{
		if (!Start[Index].Equals(Pose[Index]))
		{
			bChanged = true;
			break;
		}
	}
	TestTrue(TEXT("Scrubbing changes the pose"), bChanged);
	if (!TestTrue(TEXT("Attack montage has root motion"), View->bHasRootMotion)) return false;
	TestTrue(TEXT("Displacement enabled by default"), View->bDisplacement);
	TestTrue(TEXT("Trajectory enabled by default"), View->bShowTrajectory);
	TestTrue(TEXT("Attack shapes enabled by default"), View->bShowShapeTraces);
	if (!TestTrue(TEXT("Cached path has displacement"), View->Trajectory.Num() > 2 && View->PathLength > 0.1)) return false;
	const float SampleTime = View->Duration() * 0.6f;
	const auto Expected = Montage->ExtractRootMotionFromTrackRange(0.f, SampleTime, FAnimExtractContext(double(SampleTime), true));
	View->ScrubTo(SampleTime);
	TestTrue(TEXT("Default preview follows root motion"), View->Mesh->GetComponentTransform().Equals(Expected, 0.001));
	View->SetDisplacement(false);
	TestTrue(TEXT("In place keeps component at origin"), View->Mesh->GetComponentTransform().Equals(FTransform::Identity));
	const auto RootPose = View->Mesh->GetComponentSpaceTransforms()[0];
	View->SetDisplacement(true);
	TestTrue(TEXT("Toggle applies montage transform"), View->Mesh->GetComponentTransform().Equals(Expected, 0.001));
	TestTrue(TEXT("Toggle preserves component pose"), View->Mesh->GetComponentSpaceTransforms()[0].Equals(RootPose));
	TestFalse(TEXT("Toggle preserves pause"), View->bPlaying);
	View->ScrubTo(View->Duration());
	TestTrue(TEXT("Path ends at montage end"), View->Trajectory.Last().Equals(View->Mesh->GetComponentLocation(), 0.001));
	View->ScrubTo(0.f);
	TestTrue(TEXT("At start there is no displacement"), View->Mesh->GetComponentTransform().Equals(FTransform::Identity));
	View->ScrubTo(SampleTime);
	TestTrue(TEXT("Seeking back does not accumulate"), View->Mesh->GetComponentTransform().Equals(Expected, 0.001));
	View->ScrubTo(View->Duration() - 0.005f);
	View->TogglePlayback();
	View->Advance(0.02f);
	TestEqual(TEXT("New loop starts near origin time"), View->GetPosition(), 0.01f, 1.e-5f);
	TestTrue(TEXT("No previous loop displacement"), View->Mesh->GetComponentTransform().Equals(View->ExtractMotion(0.01f), 0.001));
	{
		auto Chain = SNew(SWcSkillViewport).ComboTitle(FText::FromString(TEXT("连招预览")));
		TestFalse(TEXT("An empty preview does not consume initial framing"), Chain->bCameraFramed);
		TestTrue(TEXT("Preview first clip"), Chain->PlayComboClip(Montage, 1.f, NAME_None, false));
		TestTrue(TEXT("Frame first playable clip"), Chain->bCameraFramed);
		const FVector CameraLocation(451.f, -319.f, 270.f);
		const FRotator CameraRotation(-20.f, 137.f, 0.f);
		const auto Camera = Chain->GetViewportClient();
		{
			auto& Throttle = FSlateThrottleManager::Get();
			auto Request = Throttle.EnterResponsiveMode();
			const bool bThrottled = !Throttle.IsAllowingExpensiveTasks();
			Camera->bNeedsRedraw = false;
			Chain->Advance(0.01f);
			Throttle.LeaveResponsiveMode(Request);
			TestTrue(TEXT("Combo playback advances under Slate throttling"), Chain->GetPosition() > 0.f);
			if (bThrottled) TestTrue(TEXT("Graph pan requests a viewport redraw"), Camera->bNeedsRedraw);
		}
		Camera->SetViewLocation(CameraLocation);
		Camera->SetViewRotation(CameraRotation);
		auto CameraUnchanged = [&]
		{
			return Camera->GetViewLocation().Equals(CameraLocation, 0.001) && Camera->GetViewRotation().Equals(CameraRotation, 0.001);
		};
		Chain->PlayComboClip(DuplicateObject<UAnimMontage>(Montage, GetTransientPackage()), 1.f, NAME_None, false);
		TestTrue(TEXT("Changing montage preserves camera"), CameraUnchanged());
		Chain->PlayComboClip(Montage, 1.f, NAME_None, false);
		Chain->ScrubTo(SampleTime);
		TestTrue(TEXT("Continue same montage"), Chain->PlayComboClip(Montage, 1.f, NAME_None, true));
		TestTrue(TEXT("Carry previous transform"), Chain->Mesh->GetComponentTransform().Equals(Expected, 0.001));
		TestTrue(TEXT("Chaining preserves camera"), CameraUnchanged());
		Chain->ScrubTo(SampleTime);
		TestTrue(TEXT("Accumulate transforms"), Chain->Mesh->GetComponentTransform().Equals(Expected * Expected, 0.001));
		Chain->PlayComboClip(Montage, 1.f, NAME_None, false);
		TestTrue(TEXT("Replaying chain resets origin"), Chain->Mesh->GetComponentTransform().Equals(FTransform::Identity));
		TestTrue(TEXT("Restarting preserves camera"), CameraUnchanged());
		int32 Finished = 0;
		Chain->OnClipEnded.BindLambda([&Finished] { ++Finished; });
		Chain->ScrubTo(Chain->Duration() - 0.001f);
		Chain->TogglePlayback();
		Chain->Advance(0.05f);
		Chain->Advance(0.05f);
		TestEqual(TEXT("Combo end fires once"), Finished, 1);
		const float Cut = Chain->Duration() * 0.6f;
		const float Blend = Chain->Duration() * 0.2f;
		auto* Next = DuplicateObject<UAnimMontage>(Montage, GetTransientPackage());
		Next->RateScale = 1.f;
		if (!TestTrue(TEXT("Open two-clip preview"), Chain->BeginTransition(Next, 1.f, NAME_None, Cut, Blend, true))) return false;
		auto* Pair = Chain->GetTransition();
		TestEqual(TEXT("Source playback seconds"), Pair->SourceLength, Montage->GetPlayLength() * 2.f);
		TestEqual(TEXT("Destination playback seconds"), Pair->TargetLength, Next->GetPlayLength());
		const float Middle = Cut + Blend * 0.5f;
		Chain->SeekTransition(Middle, false);
		TestTrue(TEXT("Equal midpoint weights"), FMath::IsNearlyEqual(Pair->Alpha(Middle), 0.5f, 0.001f));
		const auto MidRoot = Chain->CurrentMotion;
		const auto SourcePose = Chain->Mesh->GetBoneSpaceTransformsView();
		const auto TargetPose = Chain->TargetMesh->GetBoneSpaceTransformsView();
		const auto& Mixed = Chain->Mesh->GetComponentSpaceTransforms();
		TestTrue(TEXT("Second pose sampled"), !TargetPose.IsEmpty() && TargetPose.Num() == SourcePose.Num());
		bool bMixed = false;
		for (int32 i = 1; i < TargetPose.Num() && i < SourcePose.Num(); ++i)
		{
			if (SourcePose[i].Equals(TargetPose[i], 0.01f)) continue;
			const int32 Parent = Chain->Mesh->GetSkeletalMeshAsset()->GetRefSkeleton().GetParentIndex(i);
			if (Parent == INDEX_NONE) continue;
			FTransform ExpectedLocal;
			ExpectedLocal.Blend(SourcePose[i], TargetPose[i], Pair->Alpha(Middle));
			bMixed = Mixed[i].Equals(ExpectedLocal * Mixed[Parent], 0.001f);
			break;
		}
		TestTrue(TEXT("Blended pose uses local bones"), bMixed);
		Chain->SeekTransition(Pair->End() - 0.001f, true);
		Chain->Advance(0.02f);
		TestTrue(TEXT("Wrap transition independently of chain"), Pair->Time < Pair->Begin() + 0.03f && Finished == 1);
		Chain->SeekTransition(Middle, false);
		TestTrue(TEXT("No drift after loop"), Chain->CurrentMotion.Equals(MidRoot, 0.001f));
		Next->RateScale = 2.f;
		FPropertyChangedEvent RateChange(FindFProperty<FProperty>(UAnimSequenceBase::StaticClass(), TEXT("RateScale")));
		Chain->OnAssetChanged(Next, RateChange);
		TestTrue(TEXT("Paired preview observes target edits"), Chain->bMotionDirty);
		Chain->RefreshChangedAssets();
		if (!TestTrue(TEXT("Keep valid transition after edit"), Chain->GetTransition() == Pair)) return false;
		TestEqual(TEXT("Updated target duration"), Pair->TargetLength, Next->GetPlayLength() * 0.5f);
		TestTrue(TEXT("Preserve paused cursor and loop"), !Chain->bPlaying && Pair->Time == Middle && Pair->bLoop);
		Chain->SetTransitionTiming(Pair->SourceLength, 2.f);
		TestEqual(TEXT("No overlap at end"), Pair->Blend, 0.f);
		Chain->EndTransition();
		TestTrue(TEXT("Return to single clip"), !Chain->GetTransition() && CameraUnchanged());
	}
	View->SetDisplacement(false);
	TestTrue(TEXT("In place resets transform"), View->Mesh->GetComponentTransform().Equals(FTransform::Identity));
	View->ScrubTo(0.f);

	// 仅在临时副本上编辑，保留原动画的所有通知。
	const auto Panel = Timeline->MakeSidebar();
	const int32 Count = Montage->Notifies.Num();
	Timeline->AddNotify(UAnimNotify_PlaySound::StaticClass(), 0.01f, 0);
	if (!TestEqual(TEXT("Add instant"), Montage->Notifies.Num(), Count + 1)) return false;
	const FGuid Instant = Timeline->Selected;
	auto* Sound = Cast<UAnimNotify_PlaySound>(Timeline->DetailsObject.Get());
	if (!TestNotNull(TEXT("Instant selected"), Sound)) return false;
	Sound->VolumeMultiplier = 0.25f;
	FPropertyChangedEvent PropertyChange(FindFProperty<FProperty>(UAnimNotify_PlaySound::StaticClass(), TEXT("VolumeMultiplier")));
	Timeline->OnDetailsEdited(PropertyChange);
	TestEqual(TEXT("Details edits source instance"), CastChecked<UAnimNotify_PlaySound>(Timeline->FindSelected()->Notify.Get())->VolumeMultiplier, 0.25f);
	Timeline->CopySelected();
	Sound->VolumeMultiplier = 0.75f;
	const int32 TrackCount = Montage->AnimNotifyTracks.Num();
	Timeline->InsertTrack(0);
	Timeline->RenameTrack(0, TEXT("TestAudioTrack"));
	Timeline->Paste(0.08f, 0);
	if (!TestNotNull(TEXT("Paste selects independent event"), Timeline->FindSelected())) return false;
	auto* SoundCopy = Cast<UAnimNotify_PlaySound>(Timeline->FindSelected()->Notify.Get());
	if (!TestNotNull(TEXT("Copy has matching type"), SoundCopy)) return false;
	TestTrue(TEXT("New GUID and independent notify"), Timeline->Selected != Instant && SoundCopy != Sound);
	TestEqual(TEXT("Clipboard kept copied properties"), SoundCopy->VolumeMultiplier, 0.25f);
	Timeline->MoveTrack(0, 1);
	TestEqual(TEXT("Reorder keeps event on named track"), Timeline->FindSelected()->TrackIndex, 1);
	TestEqual(TEXT("Track name follows reorder"), Montage->AnimNotifyTracks[1].TrackName, FName(TEXT("TestAudioTrack")));
	GEditor->UndoTransaction();
	Timeline->RefreshTracks(Montage);
	TestEqual(TEXT("Paste target follows undo"), Timeline->ActiveTrack, 0);
	GEditor->RedoTransaction();
	Timeline->RefreshTracks(Montage);
	TestEqual(TEXT("Paste target follows redo"), Timeline->ActiveTrack, 1);
	const FGuid FirstCopy = Timeline->Selected;
	Timeline->LockedTracks.Add(Montage->AnimNotifyTracks[0].TrackName);
	Timeline->Paste(0.08f, 1);
	if (!TestNotNull(TEXT("Same-time paste"), Timeline->FindSelected())) return false;
	const int32 Resolved = Timeline->FindSelected()->TrackIndex;
	TestTrue(TEXT("Conflict avoids locked and occupied tracks"), Resolved != 0 && Resolved != 1);
	Timeline->DeleteSelected();
	if (Montage->AnimNotifyTracks.Num() > TrackCount + 1) Timeline->RemoveTrack(Resolved);
	Timeline->LockedTracks.Reset();
	Timeline->Select(FirstCopy);
	Timeline->DeleteSelected();
	Timeline->LockedTracks.Add(TEXT("TestAudioTrack"));
	Timeline->Paste(0.08f, 1);
	TestEqual(TEXT("Paste blocked on locked track"), Montage->Notifies.Num(), Count + 1);
	Timeline->LockedTracks.Reset();
	Timeline->RemoveTrack(1);
	TestEqual(TEXT("Remove empty track"), Montage->AnimNotifyTracks.Num(), TrackCount);
	Timeline->Select(Instant);
	Timeline->SetTiming(0.04f, 0.f, 0);
	TestTrue(TEXT("Move instant"), FMath::IsNearlyEqual(Timeline->FindSelected()->GetTime(), 0.04f));
	Timeline->AddNotify(UAnimNotify_BlockNode::StaticClass(), 0.12f, 0);
	if (!TestEqual(TEXT("Add state"), Montage->Notifies.Num(), Count + 2)) return false;
	TestTrue(TEXT("State details"), Timeline->DetailsObject.Get() == Timeline->FindSelected()->NotifyStateClass.Get());
	auto DragBy = [&](SWcSkillTimeline::EDrag Mode, float Delta)
	{
		using FItem = SWcSkillTimeline::FItem;
		const auto* Item = Timeline->Items.FindByPredicate([&](const FItem& It) { return It.Guid == Timeline->Selected; });
		if (!Item) return false;
		Timeline->Original = Timeline->Pending = *Item;
		Timeline->GrabTime = Item->Start;
		Timeline->Drag = Mode;
		Timeline->UpdateDrag(Item->Start + Delta, Item->Row);
		Timeline->CommitDrag();
		return true;
	};
	using EDrag = SWcSkillTimeline::EDrag;
	TestTrue(TEXT("Move state"), DragBy(EDrag::Move, 0.02f));
	TestTrue(TEXT("Resize start"), DragBy(EDrag::Start, -0.01f));
	TestTrue(TEXT("Resize end"), DragBy(EDrag::End, 0.03f));
	Timeline->Drag = EDrag::End;
	Timeline->Original = Timeline->Pending;
	Timeline->GrabTime = Timeline->Original.End;
	Timeline->UpdateDrag(Timeline->GrabTime + 0.05f, Timeline->Original.Row);
	Timeline->OnMouseCaptureLost(FCaptureLostEvent());
	TestTrue(TEXT("Canceled resize restores cursor"), FMath::IsNearlyEqual(View->GetPosition(), Timeline->Original.End));
	// 持续时间由两个 float 时间戳相减得到，允许一微秒的舍入误差。
	constexpr float Tolerance = 1.e-6f;
	TestEqual(TEXT("Start persisted"), Timeline->FindSelected()->GetTime(), 0.13f, Tolerance);
	TestEqual(TEXT("End persisted"), Timeline->FindSelected()->EndLink.GetTime(), 0.27f, Tolerance);
	TestEqual(TEXT("Duration persisted"), Timeline->FindSelected()->GetDuration(), 0.14f, Tolerance);
	GEditor->UndoTransaction();
	if (!TestNotNull(TEXT("State after undo"), Timeline->FindSelected())) return false;
	TestEqual(TEXT("Undo last resize"), Timeline->FindSelected()->GetDuration(), 0.11f, Tolerance);
	GEditor->RedoTransaction();
	if (!TestNotNull(TEXT("State after redo"), Timeline->FindSelected())) return false;
	TestEqual(TEXT("Redo last resize"), Timeline->FindSelected()->GetDuration(), 0.14f, Tolerance);
	using ETimingField = SWcSkillTimeline::ETimingField;
	Timeline->bTimingFrames = true;
	const float Rate = Timeline->FramesPerSecond();
	TestTrue(TEXT("Frame display uses montage rate"), FMath::IsNearlyEqual(Timeline->TimingValue(ETimingField::End).GetValue(), 0.27f * Rate, 0.001f));
	Timeline->CommitTiming(ETimingField::End, 0.25f * Rate);
	TestEqual(TEXT("End edit keeps start"), Timeline->FindSelected()->GetTime(), 0.13f, Tolerance);
	TestEqual(TEXT("Frame edit adjusts duration"), Timeline->FindSelected()->GetDuration(), 0.12f, Tolerance);
	Timeline->bTimingFrames = false;
	Timeline->CommitTiming(ETimingField::End, 0.27f);
	TestEqual(TEXT("Seconds restore duration"), Timeline->FindSelected()->GetDuration(), 0.14f, Tolerance);
	// 打断窗口已抵达末尾时，手填更晚的起点不能被旧时长推回。
	const float Limit = Montage->GetPlayLength();
	Timeline->CommitTiming(ETimingField::End, Limit);
	Timeline->CommitTiming(ETimingField::Start, Limit - 0.1f);
	TestEqual(TEXT("Start edit at tail wins over old duration"), Timeline->FindSelected()->GetTime(), Limit - 0.1f, Tolerance);
	TestEqual(TEXT("Shorten state at tail"), Timeline->FindSelected()->GetDuration(), 0.1f, Tolerance);
	TestEqual(TEXT("End link stays at montage end"), Timeline->FindSelected()->EndLink.GetTime(), Limit, Tolerance);
	Timeline->CommitTiming(ETimingField::End, Limit - 0.2f);
	TestEqual(TEXT("Invalid end preserves state"), Timeline->FindSelected()->GetDuration(), 0.1f, Tolerance);
	Timeline->CommitTiming(ETimingField::Duration, 0.5f);
	TestEqual(TEXT("Oversized duration preserves start"), Timeline->FindSelected()->GetTime(), Limit - 0.1f, Tolerance);
	Timeline->bTimingFrames = true;
	Timeline->CommitTiming(ETimingField::Start, (Limit - 0.05f) * Rate);
	TestEqual(TEXT("Frame entry at tail"), Timeline->FindSelected()->GetTime(), Limit - 0.05f, Tolerance);
	Timeline->bTimingFrames = false;
	Timeline->CommitTiming(ETimingField::Start, 0.13f);
	Timeline->CommitTiming(ETimingField::Duration, 0.14f);
	const FGuid StateId = Timeline->Selected;
	// 隐藏窗口用于 Slate 输入框和焦点切换，指针事件直接交给时间轴以兼容 NullRHI。
	{
		auto& App = FSlateApplication::Get();
		const auto OldFocus = App.GetKeyboardFocusedWidget();
		auto Window = SNew(SWindow).ClientSize(FVector2D(1400, 720))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(3.f)[Timeline]
			+ SHorizontalBox::Slot().FillWidth(1.f)[Panel]
		];
		App.AddWindow(Window, false);
		Window->SlatePrepass();
		FWidgetPath Path;
		if (TestTrue(TEXT("Timeline has a Slate path"), App.GeneratePathToWidgetUnchecked(Timeline, Path)))
		{
			const FGeometry Geometry = Path.Widgets.Last().Geometry;
			Timeline->Zoom = 1.f;
			Timeline->Offset = 0.f;
			Timeline->FirstRow = 0;
			Timeline->Tick(Geometry, 0., 0.f);
			App.SetKeyboardFocus(Timeline->TimingInputs[0].Pin());
			auto Text = App.GetKeyboardFocusedWidget();
			if (TestTrue(TEXT("Start field receives text focus"), Text && Text->GetType() == FName(TEXT("SEditableText"))))
			{
				StaticCastSharedPtr<SEditableText>(Text)->SelectAllText();
				for (TCHAR Ch : FString(TEXT("0.16")))
					Text->OnKeyChar(Text->GetCachedGeometry(), FCharacterEvent(Ch, FModifierKeysState(), 0u, false));
			}
			auto Click = [&](FGuid Id, float ReleaseDelta)
			{
				Timeline->Tick(Geometry, 0., 0.f);
				const auto* Item = Timeline->Items.FindByPredicate([Id](const auto& It) { return It.Guid == Id; });
				if (!Item || Item->Lane < 0) return false;
				const float X = Timeline->LabelWidth + (Item->Start + Item->End) * 0.5f *
					(Geometry.GetLocalSize().X - Timeline->LabelWidth) / Timeline->Length;
				const FVector2D Down = Geometry.LocalToAbsolute(FVector2D(X, (Item->Lane - Timeline->FirstRow + 1.5f) * Timeline->RowHeight));
				const FVector2D Up = Down + FVector2D(ReleaseDelta, 0.f);
				const TSet<FKey> Buttons{EKeys::LeftMouseButton};
				const auto Reply = Timeline->OnMouseButtonDown(Geometry, FPointerEvent(0, Down, Down, Buttons, EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
				if (Reply.GetMouseCaptor() != Timeline || Timeline->Selected != Id) return false;
				Timeline->UpdatePointerDrag(Geometry, FPointerEvent(0, Up, Down, TSet<FKey>(), EKeys::LeftMouseButton, 0.f, FModifierKeysState()));
				Timeline->CommitDrag();
				return Timeline->Selected == Id;
			};
			Timeline->bSnap = true;
			TestTrue(TEXT("Click instant while editing state"), Click(Instant, 1.f));
			if (auto* Target = Timeline->FindSelected())
				TestEqual(TEXT("New selection unaffected by focus loss or jitter"), Target->GetTime(), 0.04f, Tolerance);
			TestTrue(TEXT("Reselect state"), Click(StateId, 0.f));
			if (auto* State = Timeline->FindSelected())
				TestEqual(TEXT("Focus loss commits original state"), State->GetTime(), 0.16f, Tolerance);
			Timeline->bSnap = false;
			TestTrue(TEXT("Drag ending without intermediate move"), Click(StateId, 24.f));
			if (auto* Moved = Timeline->FindSelected())
				TestTrue(TEXT("Release position applied"), Moved->GetTime() > 0.16f);
			Timeline->CommitTiming(ETimingField::Start, 0.153333f);
			App.SetKeyboardFocus(Timeline->TimingInputs[0].Pin());
			TestTrue(TEXT("Leave rounded field without typing"), Click(Instant, 0.f));
			TestTrue(TEXT("Return after focus-only change"), Click(StateId, 0.f));
			if (auto* State = Timeline->FindSelected())
				TestEqual(TEXT("Display precision does not change stored time"), State->GetTime(), 0.153333f, Tolerance);
			Timeline->Zoom = 2.f;
			Timeline->Tick(Geometry, 0., 0.f);
			const float CursorBeforePan = View->GetPosition();
			const float Width = Geometry.GetLocalSize().X - Left;
			auto PanBy = [&](float Fraction, float Y)
			{
				const FVector2D From = Geometry.LocalToAbsolute(FVector2D(Left + Width * 0.5f, Y));
				const FVector2D To = Geometry.LocalToAbsolute(FVector2D(Left + Width * (0.5f + Fraction), Y));
				const TSet<FKey> Right{EKeys::RightMouseButton};
				const auto Reply = Timeline->OnMouseButtonDown(Geometry, FPointerEvent(0, From, From, Right, EKeys::RightMouseButton, 0.f, FModifierKeysState()));
				if (Reply.GetMouseCaptor() != Timeline || !Timeline->Pan.IsSet()) return false;
				Timeline->UpdatePointerDrag(Geometry, FPointerEvent(0, To, From, Right, EKeys::Invalid, 0.f, FModifierKeysState()));
				Timeline->OnMouseButtonUp(Geometry, FPointerEvent(0, To, From, TSet<FKey>(), EKeys::RightMouseButton, 0.f, FModifierKeysState()));
				return !Timeline->Pan.IsSet() && Timeline->bDragStarted;
			};
			TestTrue(TEXT("Right drag on notify row"), PanBy(-0.25f, (Timeline->NotifyBase + 1.5f) * Timeline->RowHeight));
			TestEqual(TEXT("Pan uses visible time and excludes labels"), Timeline->Offset, Limit * 0.125f, Tolerance);
			TestTrue(TEXT("Right drag ruler to end"), PanBy(-2.f, 10.f));
			TestEqual(TEXT("Pan clamps at end"), Timeline->Offset, Limit * 0.5f, Tolerance);
			TestTrue(TEXT("Right drag ruler to start"), PanBy(2.f, 10.f));
			TestEqual(TEXT("Pan clamps at start"), Timeline->Offset, 0.f);
			TestTrue(TEXT("Pan leaves selection and cursor alone"), Timeline->Selected == StateId && View->GetPosition() == CursorBeforePan);
			Timeline->Zoom = 1.f;
		}
		App.SetKeyboardFocus(OldFocus);
		App.DestroyWindowImmediately(Window);
		Timeline->Select(StateId);
		Timeline->CommitTiming(ETimingField::Start, 0.13f);
	}
	Timeline->DuplicateSelected();
	if (!TestNotNull(TEXT("State duplicate selected"), Timeline->FindSelected())) return false;
	TestTrue(TEXT("State duplicate has new identity"), Timeline->Selected != StateId);
	TestEqual(TEXT("State duplicate preserves duration"), Timeline->FindSelected()->GetDuration(), 0.14f, Tolerance);
	Timeline->DeleteSelected();
	Timeline->Select(StateId);
	Timeline->bCopyDrag = true;
	Timeline->bSnap = true;
	TestTrue(TEXT("Alt drag state"), DragBy(EDrag::Move, -0.087f));
	TestTrue(TEXT("Alt drag creates a copy"), Timeline->Selected != StateId);
	TestEqual(TEXT("Drag copy snaps to frame"), Timeline->FindSelected()->GetTime(), Timeline->Snap(0.043f), Tolerance);
	Timeline->bCopyDrag = false;
	Timeline->bSnap = false;
	Timeline->DeleteSelected();
	Timeline->Select(StateId);
	Timeline->DeleteSelected();
	TestEqual(TEXT("Delete state"), Montage->Notifies.Num(), Count + 1);
	Timeline->Select(Instant);
	Montage->Notifies.RemoveAll([Instant](const FAnimNotifyEvent& Event) { return Event.Guid == Instant; });
	Montage->RefreshCacheData();
	Timeline->RefreshTracks(Montage);
	TestFalse(TEXT("External delete clears selection"), Timeline->Selected.IsValid());
	TestFalse(TEXT("External delete clears details"), Timeline->DetailsObject.IsValid());

	// 捕获实际发给 PDI 的线框，校验预览组件变换和骨骼空间偏移都只应用一次。
	struct FPreviewBounds final : FSimpleElementCollector
	{
		FBox Bounds{ForceInit};
		virtual bool IsHitTesting() override { return false; }
		virtual void DrawLine(const FVector& A, const FVector& B, const FLinearColor& Color, uint8, float, float, bool) override
		{
			if (Color == FLinearColor::Blue)
			{
				Bounds += A;
				Bounds += B;
			}
		}
		virtual void DrawTranslucentLine(const FVector& A, const FVector& B, const FLinearColor& Color, uint8 Layer, float Width, float Bias, bool Screen) override
		{
			DrawLine(A, B, Color, Layer, Width, Bias, Screen);
		}
	};
	Timeline->AddNotify(UAnimNotifyState_ShapeTrace::StaticClass(), SampleTime - 0.05f, 0);
	const auto* ShapeEvent = Timeline->FindSelected();
	if (!TestNotNull(TEXT("ShapeTrace selected"), ShapeEvent)) return false;
	auto* Trace = Cast<UAnimNotifyState_ShapeTrace>(ShapeEvent->NotifyStateClass.Get());
	if (!TestNotNull(TEXT("ShapeTrace details"), Trace)) return false;
	TestEqual(TEXT("Notify uses DisplayName"), Timeline->NotifyDisplayName(*ShapeEvent).ToString(),
		Trace->GetClass()->GetDisplayNameText().ToString());
	FDamageTraceBody& Body = Trace->Shapes[0];
	Body.Shape = EDamageTraceShape::Box;
	Body.Color = FLinearColor::Blue;
	Body.SocketName = View->Mesh->DoesSocketExist(TEXT("hand_r")) ? FName(TEXT("hand_r")) : View->Mesh->GetBoneName(1);
	Body.LocalTransform.SetTranslation(FVector(12, 5, 7));
	auto DrawBounds = [&]()
	{
		FPreviewBounds Lines;
		View->DrawShapeTraces(&Lines);
		return Lines.Bounds;
	};
	View->ScrubTo(0.f);
	TestFalse(TEXT("Before trace window"), bool(DrawBounds().IsValid));
	for (bool bMove : {false, true})
	{
		View->SetDisplacement(bMove);
		for (float Time : {SampleTime - 0.03f, SampleTime, SampleTime + 0.03f})
		{
			View->ScrubTo(Time);
			const FBox Bounds = DrawBounds();
			const FVector Center = (Body.LocalTransform * View->Mesh->GetSocketTransform(Body.SocketName)).GetLocation();
			TestTrue(TEXT("Trace center follows animated socket"), Bounds.IsValid && Bounds.GetCenter().Equals(Center, 0.01));
		}
	}
	View->bShowShapeTraces = false;
	TestFalse(TEXT("Preview toggle hides trace"), bool(DrawBounds().IsValid));
	View->bShowShapeTraces = true;
	View->ScrubTo(View->Duration());
	TestFalse(TEXT("After trace window"), bool(DrawBounds().IsValid));
	View->LoadMontage(nullptr);
	TestTrue(TEXT("Empty montage clears path"), View->Trajectory.IsEmpty() && !View->bHasRootMotion);
	Timeline->RefreshTracks(View->GetMontage());
	TestTrue(TEXT("Empty timeline releases tracks"), Timeline->Items.IsEmpty() && Timeline->Rows.IsEmpty());
	TestFalse(TEXT("Empty preview disables playback"), View->CanPlay());
	TestNull(TEXT("Empty preview releases mesh"), View->Mesh->GetSkeletalMeshAsset());
	return true;
}
#endif
