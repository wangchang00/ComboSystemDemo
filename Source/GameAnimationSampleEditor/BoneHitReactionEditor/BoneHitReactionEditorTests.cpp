#include "SBoneHitViewport.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Editor.h"
#include "Animation/AnimSequence.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "ISinglePropertyView.h"
#include "PropertyHandle.h"
#include "SBoneHitTree.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "GameAnimationSample/Animation/BoneHit/WcBoneHitReactionConfig.h"
#include "Misc/AutomationTest.h"
#include "SBoneHitPanel.h"
#include "Subsystems/AssetEditorSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcBoneHitEditorTest, "GameAnimationSample.Animation.BoneHitReactionEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcBoneHitEditorTest::RunTest(const FString& Parameters)
{
	auto* Asset = LoadObject<UWcBoneHitReactionConfig>(nullptr, TEXT("/Game/Data/AnimationData/DA_BoneHitReaction.DA_BoneHitReaction"));
	if (!TestNotNull(TEXT("Configuration"), Asset)) return false;
	const bool bDirty = Asset->GetPackage()->IsDirty();
	auto* Editors = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	const bool bAlreadyOpen = Editors->FindEditorForAsset(Asset, false) != nullptr;
	if (!bAlreadyOpen) Editors->OpenEditorForAsset(Asset);
	auto* Editor = Editors->FindEditorForAsset(Asset, false);
	TestTrue(TEXT("Asset opens in its own toolkit"), Editor && Editor->GetEditorName() == TEXT("WcBoneHitReactionEditor"));
	if (!bAlreadyOpen) Editors->CloseAllEditorsForAsset(Asset);
	TestEqual(TEXT("Preview does not dirty asset"), Asset->GetPackage()->IsDirty(), bDirty);

	auto* Config = NewObject<UWcBoneHitReactionConfig>();
	const auto Panel = SNew(SBoneHitPanel, Config);
	const auto View = Panel->View;
	const auto& P = View->GetPreview();
	if (!TestTrue(TEXT("Head links sampled"), P.Readings.Num() == 4 && P.Warning.IsEmpty())) return false;
	const double Initial = P.Readings[0].Current;
	TestTrue(TEXT("Peak and parent rotation"), Initial > 6. && P.Readings[0].InheritedPoseAngle > Initial);
	const FName Head(TEXT("head"));
	const FVector Aim = View->Result->GetBoneLocation(Head) + FVector(0., 0., 7.);
	const FVector Ray = -FVector::RightVector;
	if (!TestTrue(TEXT("Physics Asset pick in displayed pose"), View->Pick(Aim - Ray * 150. + FVector(2.,0.,0.), Ray))) return false;
	if (!TestTrue(TEXT("Head contact, not origin"), Panel->Bone == Head && View->HasContact() && View->LocalContact.Size() > 1. && P.Joints.Contains(Head))) return false;
	const auto Contact = View->LocalContact;
	if (!TestEqual(TEXT("Picker lists the active region"), Panel->BoneOptions.Num(), 3)) return false;
	Panel->BonePicker->SetSelectedItem(Panel->BoneOptions[1], ESelectInfo::OnNavigation);
	TestTrue(TEXT("Keyboard navigation keeps contact until confirmed"), View->HasContact() && Panel->Bone == Head);
	const double BeforeSwitch = P.Position;
	Panel->SetReadingMode(true);
	TestTrue(TEXT("Position tab preserves contact and sample"), View->HasContact() && P.Position == BeforeSwitch &&
		Panel->ReadingText(0, 2).ToString() == FString::Printf(TEXT("%.2f"), P.Readings[0].BaseLength));
	Panel->SetReadingMode(false);
	TestTrue(TEXT("Rotation tab restores degrees"), Panel->ReadingText(0, 0).ToString() == FString::Printf(TEXT("%.2f"), P.Readings[0].Current));
	const auto FirstAxis = P.Joints[Head].Axis;
	const FVector Expected = View->Source->GetBoneTransform(Head).TransformPosition(Contact);
	TestTrue(TEXT("Contact rebased to source pose"), View->Point.Equals(Expected, .001));
	const auto AimAgain = View->Result->GetBoneLocation(Head) + FVector(-2., 0., 7.);
	if (!TestTrue(TEXT("Pick opposite side"), View->Pick(AimAgain - Ray * 150., Ray) && P.Joints.Contains(Head))) return false;
	TestTrue(TEXT("Different torque for same bone"), !P.Joints[Head].Axis.Equals(FirstAxis, .001));
	const auto Anchor = View->Point;
	TestFalse(TEXT("Miss does not select a different bone"), View->Pick(Aim + FVector(1000.,0.,0.), Ray));
	View->DragCamera = FRotator(-6., -115., 0.);
	View->DragSource = View->DragCamera.UnrotateVector(-Ray);
	TestTrue(TEXT("No jump on drag start"), View->DragDirection(FVector2D::ZeroVector).Equals(Ray, .001));
	const FVector Dragged = View->DragDirection(FVector2D(80.,-55.));
	View->OnDirection.Execute(Dragged);
	TestTrue(TEXT("Gizmo preserves contact and changes direction"), View->Point.Equals(Anchor) && View->PickMessage.IsEmpty() &&
		Panel->Direction.Equals(Dragged) && Dragged.IsNormalized() && !Dragged.Equals(Ray) && Dragged.Z < 0.);
	TestTrue(TEXT("Measured arc matches sampled rotation"), FMath::IsNearlyEqual(
		FMath::RadiansToDegrees(FMath::Abs(P.Readings[0].SignedRadians)), P.Readings[0].Current, .001));
	TestTrue(TEXT("Picking while holding stays at peak"), View->bHold && !View->IsPlaying() && P.Position == P.PeakTime);
	View->Scrub(0.);
	const FVector RestAim = View->Result->GetBoneLocation(Head) + FVector(0., 0., 7.);
	TestTrue(TEXT("Picking when paused restarts playback"), View->Pick(RestAim - Ray * 150., Ray) &&
		View->IsPlaying() && P.Position == 0.);
	View->HoldPeak();
	Panel->SetDirection(Ray);
	Panel->BonePicker->SetSelectedItem(Panel->BoneOptions[2], ESelectInfo::OnKeyPress);
	TestTrue(TEXT("Confirming a picker item uses its origin"), Panel->Bone == TEXT("neck_01") && !View->HasContact());
	Panel->PreviewBone(Head);
	TestTrue(TEXT("Tree restores original bone-origin response"), !View->HasContact() && FMath::IsNearlyEqual(P.Readings[0].Current, Initial));
	View->ShowOriginal(true);
	View->Scrub(P.Duration);
	TestTrue(TEXT("Recovered"), P.Readings[0].Current == 0. && P.Readings[0].InheritedPoseAngle < .001);
	View->Scrub(P.PeakTime);
	TestTrue(TEXT("Seek backward restores same sample"), FMath::IsNearlyEqual(P.Readings[0].Current, Initial));
	View->HoldPeak(TEXT("spine_05"));
	TestTrue(TEXT("Individual delayed peak"), P.Position > P.PeakTime);
	View->HoldPeak();
	Config->MaxBoneAngle = 2.f;
	auto* Angle = FindFProperty<FProperty>(Config->GetClass(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, MaxBoneAngle));
	FPropertyChangedEvent Edit(Angle, EPropertyChangeType::Interactive);
	Config->PostEditChangeProperty(Edit);
	TestTrue(TEXT("Limit and peak refresh"), P.Readings[0].bLimited && FMath::IsNearlyEqual(P.Readings[0].Current, 2., .001));
	Panel->SelectRegion(1);
	if (!TestTrue(TEXT("Switch to chest"), P.Readings.Num() == 3 && P.Readings[0].Bone == TEXT("spine_04"))) return false;
	Panel->Impact = EHitImpact::Heavy;
	Panel->Direction = FVector::ForwardVector;
	Panel->Refresh();
	TestTrue(TEXT("Side hit on the chest"), P.Readings[0].bLimited && FMath::IsNearlyEqual(P.Readings[0].Peak, 2., .001));
	View->TogglePlay();
	TestTrue(TEXT("Play from peak restarts"), View->IsPlaying() && P.Position == 0.);
	View->Scrub(.01);
	TestFalse(TEXT("Scrubbing pauses"), View->IsPlaying());

	const auto DefaultMesh = Config->PreviewMesh;
	const auto DefaultAnim = Config->PreviewAnimation;
	auto* Crouch = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Animations/Idle/M_Neutral_Crouch_Idle_Loop.M_Neutral_Crouch_Idle_Loop"));
	auto* Other = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/UE4_Mannequin/Meshes/SKM_UE4_Mannequin.SKM_UE4_Mannequin"));
	if (!TestNotNull(TEXT("Crouch pose"), Crouch) || !TestNotNull(TEXT("Alternative model"), Other)) return false;
	const auto Standing = View->Source->GetBoneLocation(TEXT("head"));
	Panel->AnimationProperty->GetPropertyHandle()->SetValue(FAssetData(Crouch));
	TestTrue(TEXT("Animation picker changes base pose"), Config->PreviewAnimation.Get() == Crouch &&
		!Standing.Equals(View->Source->GetBoneLocation(TEXT("head")), 1.));
	Config->PreviewTime = .12f;
	Panel->Refresh();
	TestTrue(TEXT("Independent source time"), FMath::IsNearlyEqual(View->SampleTime, .12f) && FMath::IsNearlyEqual(P.Position, .01));
	Config->PreviewMesh = Other;
	Panel->Refresh();
	TestTrue(TEXT("Incompatible pose falls back without editing asset"), View->GetModel() == Other &&
		!View->BaseAnimation.IsValid() && Config->PreviewAnimation.Get() == Crouch && !Panel->MissingBones.IsEmpty());
	const auto* Saved = DuplicateObject<UWcBoneHitReactionConfig>(Config, GetTransientPackage());
	TestTrue(TEXT("Preview fields serialize"), Saved->PreviewMesh.Get() == Other && Saved->PreviewAnimation.Get() == Crouch && Saved->PreviewTime == .12f);
	Config->PreviewMesh = DefaultMesh;
	Config->PreviewAnimation = DefaultAnim;
	Panel->Refresh();
	TestTrue(TEXT("Model switch preserves mappings"), Config->Regions[0].HitBones.Contains(TEXT("neck_02")) && Panel->MissingBones.IsEmpty());
	auto& Tree = *Panel->BoneTree;
	const auto Root = Tree.Roots[0];
	Tree.Tree->SetItemExpansion(Root, false);
	Tree.Filter(FText::FromString(TEXT("hand_l")));
	if (!TestFalse(TEXT("Search keeps root"), Tree.Roots.IsEmpty())) return false;
	auto Item = Tree.Roots[0];
	while (Item->Name != TEXT("hand_l") && Item->Children.Num()) Item = Item->Children[0];
	if (!TestTrue(TEXT("Found hand"), Item->Name == TEXT("hand_l"))) return false;
	Tree.Tree->SetSelection(Item);
	Panel->PreviewBone(Item->Name);
	if (!TestTrue(TEXT("Hand routes to forearm"), Panel->Region == 5 && Panel->Bone == Item->Name && P.Warning.IsEmpty())) return false;
	TestTrue(TEXT("Search and preview do not insert mappings"), Panel->CanAddBone(false) && Panel->CanAddBone(true));
	Tree.Filter(FText::FromString(TEXT("hand_r")));
	const auto& Ref = View->GetModel()->GetRefSkeleton();
	const auto Right = Tree.Nodes[Ref.FindBoneIndex(TEXT("hand_r"))];
	const auto Existing = Tree.Nodes[Ref.FindBoneIndex(TEXT("lowerarm_l"))];
	Tree.Tree->SetItemSelection(Right, true);
	TestTrue(TEXT("Multi-selection across searches"), Tree.GetSelected().Num() == 2 && Tree.GetFilteredCount() == 1 &&
		View->Selected.Contains(Item->Name) && View->Selected.Contains(Right->Name));
	Tree.DeselectFiltered();
	TestTrue(TEXT("Remove only hidden selections"), Tree.GetFilteredCount() == 0 && View->Selected.Num() == 1 && View->Selected.Contains(Right->Name));
	Tree.Filter(FText::FromString(TEXT("no_matching_bone_123")));
	TestTrue(TEXT("No matches keeps selection"), Tree.Roots.IsEmpty() && Tree.GetFilteredCount() == 1);
	Tree.Filter(FText::GetEmpty());
	TestFalse(TEXT("Clearing search restores collapsed branches"), Tree.Tree->IsItemExpanded(Root));
	Tree.Tree->SetItemExpansion(Root, true);
	Tree.Tree->SetItemSelection(Item, true);
	Tree.Tree->SetItemSelection(Existing, true);
	const auto& Forearm = Config->Regions[5];
	const int32 Hits = Forearm.HitBones.Num(), Links = Forearm.Links.Num();
	Panel->AddSelectedBones(false);
	Panel->AddSelectedBones(true);
	TestTrue(TEXT("Batch skips existing bones and keeps weights"), Forearm.HitBones.Num() == Hits + 2 &&
		Forearm.Links.Num() == Links + 2 && Forearm.Links[0].Weight == .7f &&
		Forearm.HitBones.Contains(Item->Name) && Forearm.HitBones.Contains(Right->Name) &&
		!Panel->CanAddBone(false) && !Panel->CanAddBone(true));
	Tree.ClearSelection();
	TestTrue(TEXT("Clear all highlights"), Tree.GetSelected().IsEmpty() && View->Selected.IsEmpty());
	Panel->SelectRegion(2);
	auto& Waist = Config->Regions[2];
	Waist.Links = {{TEXT("spine_02"), 1.f}};
	Config->MaxBoneAngle = 15.f;
	Panel->Refresh();
	View->HoldPeak();
	const auto Spine3 = Tree.Nodes[Ref.FindBoneIndex(TEXT("spine_03"))];
	const auto Spine4 = Tree.Nodes[Ref.FindBoneIndex(TEXT("spine_04"))];
	Tree.Tree->SetSelection(Spine3);
	Tree.Tree->SetItemSelection(Spine4, true);
	Panel->SetInheritance(.5f);
	if (!TestTrue(TEXT("Batch inheritance shows non-link controls"), Waist.InheritanceOverrides.Num() == 2 &&
		P.Readings.Num() == 3 && Waist.Links.Num() == 1 && Panel->SelectedWeight().Get(0.f) == .5f)) return false;
	const double WaistAngle = P.Readings[0].Current;
	TestTrue(TEXT("Preview reads retained and compensated angles"), WaistAngle > 1. &&
		FMath::IsNearlyEqual(P.Readings[1].Compensation, WaistAngle * .5, .001) &&
		FMath::IsNearlyEqual(P.Readings[2].Inherited, WaistAngle * .25, .001));
	Tree.Tree->SetSelection(Spine3);
	Panel->SetInheritance(0.f);
	TestTrue(TEXT("Block applies to descendants without changing source"), P.Readings[2].InheritedPoseAngle < .001 &&
		FMath::IsNearlyEqual(P.Readings[1].Compensation, WaistAngle, .001));
	Tree.Tree->SetItemSelection(Spine4, true);
	TestFalse(TEXT("Mixed selection has no common value"), Panel->SelectedWeight().IsSet());
	using EChannel = SBoneHitPanel::EChannel;
	Panel->SetInheritance(.5f, EChannel::Position);
	TestTrue(TEXT("Independent position edit across selection"), Panel->SelectedWeight(EChannel::Position).Get(0.f) == .5f &&
		!Panel->SelectedWeight().IsSet() && Waist.InheritanceOverrides.Num() == 2);
	TestTrue(TEXT("Preview reads half displacement and stretched segment"), P.Readings[1].Displacement > .01 &&
		FMath::IsNearlyEqual(P.Readings[1].Displacement, P.Readings[1].CorrectionDistance, .001) &&
		FMath::Abs(P.Readings[1].LengthChange) > .001);
	const auto* WithRules = DuplicateObject<UWcBoneHitReactionConfig>(Config, GetTransientPackage());
	TestTrue(TEXT("Overrides persist per region"), WithRules->Regions[2].GetInheritWeight(Spine3->Name) == 0.f &&
		WithRules->Regions[2].GetInheritWeight(Spine4->Name) == .5f && WithRules->Regions[1].GetInheritWeight(Spine3->Name) == 1.f);
	TestTrue(TEXT("Position rules serialize"), WithRules->Regions[2].GetInheritWeight(Spine3->Name, true) == .5f);
	Panel->SetInheritance({}, EChannel::Position);
	TestTrue(TEXT("Restore position leaves rotation overrides"), Waist.InheritanceOverrides.Num() == 2 &&
		P.Readings[1].CorrectionDistance < .001 && P.Readings[1].Displacement > .01);
	Panel->SetInheritance(0.f, EChannel::Both);
	TestTrue(TEXT("Full lock pins the subtree"), P.Readings[2].Displacement < .001 && P.Readings[2].InheritedPoseAngle < .001);
	View->Scrub(P.Duration);
	TestTrue(TEXT("Compensation ends with the hit"), P.Readings[1].CorrectionDistance < .001);
	Panel->SetInheritance({}, EChannel::Both);
	TestTrue(TEXT("Restore removes rules without editing links"), Waist.InheritanceOverrides.IsEmpty() &&
		P.Readings.Num() == 1 && Waist.Links[0].Weight == 1.f);
	Tree.ClearSelection();
	Tree.Tree->SetItemSelection(Item, true);
	Config->PreviewMesh = Other;
	Panel->Refresh();
	TestTrue(TEXT("Mesh change clears selection"), Tree.GetSelected().IsEmpty() && View->Selected.IsEmpty());
	Config->Regions.Reset();
	Panel->Refresh();
	TestTrue(TEXT("Empty config clears picker"), Panel->BoneOptions.IsEmpty());
	TestTrue(TEXT("Empty config clears preview"), !P.Warning.IsEmpty() && P.Readings.IsEmpty() && P.Duration == 0.);
	return true;
}
#endif
