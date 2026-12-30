#include "WcBoneHitReactionCaculate.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "WcBoneHitReactionConfig.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "GameAnimationSample/HitSystem/DamageHitProcessComponent.h"
#include "GameAnimationSample/HitSystem/WcBoneHitReactionComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWcBoneHitReactionTest, "GameAnimationSample.Animation.BoneHitReaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWcBoneHitReactionTest::RunTest(const FString& Parameters)
{
	auto* Asset = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin"));
	if (!TestNotNull(TEXT("Driver skeleton"), Asset)) return false;
	auto* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Test world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Victim = World->SpawnActor<AWcCharacter>();
	if (!Victim || !TestNotNull(TEXT("Reaction component"), Victim->BoneHitReactionComponent.Get())) return false;
	auto& Mesh = *Victim->GetMesh();
	Mesh.SetSkeletalMesh(Asset);
	const auto& Config = *GetDefault<UWcBoneHitReactionConfig>();
	const FName Head = TEXT("head");
	const FVector Point = Mesh.GetBoneLocation(Head);
	const FVector Force = FVector::ForwardVector;
	FWcBoneHitReactionCaculate Calc;
	FWcBoneHitRotations Rotations;
	const auto& Direct = Rotations.Direct;
	Calc.AddHit(Mesh, Config, NAME_None, Point, Force, EHitImpact::Light, 0.);
	Calc.Sample(.03, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("No bone, no reaction"), Direct.IsEmpty());

	Calc.AddHit(Mesh, Config, Head, Point, Force, EHitImpact::Medium, 1.);
	Calc.Sample(1.004, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Head reacts before spine"), Direct.Contains(Head) && !Direct.Contains(TEXT("spine_05")));
	Calc.Sample(1.03, Config.MaxBoneAngle, Rotations);
	if (!TestTrue(TEXT("Neck and spine follow"), Direct.Num() == 4 && Direct.Contains(Head))) return false;
	const FVector First = Direct.FindRef(Head);
	TestTrue(TEXT("Head moved"), First.Size() > 0.05);
	Calc.SampleAtTime(2., Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Read-only sample after recovery is empty"), Direct.IsEmpty());
	Calc.SampleAtTime(1.03, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Preview can scrub back without losing impulses"), Direct.FindRef(Head, FVector::ZeroVector).Equals(First));
	Calc.AddHit(Mesh, Config, Head, Point, Force, EHitImpact::Medium, 1.);
	Calc.Sample(1.03, 90.f, Rotations);
	TestTrue(TEXT("Overlapping hits add"), Direct.FindRef(Head).Equals(First * 2.0));
	Calc.Sample(1.03, 3.f, Rotations);
	TestTrue(TEXT("Rotation limited"), FMath::IsNearlyEqual(Direct.FindRef(Head).Size(), FMath::DegreesToRadians(3.0), 1.e-6));

	FMemMark Mark(FMemStack::Get());
	TArray<FBoneIndexType> Required;
	for (int32 Index = 0; Index < Asset->GetRefSkeleton().GetNum(); ++Index) Required.Add(Index);
	FBoneContainer Bones(Required, UE::Anim::FCurveFilterSettings(), *Asset);
	FCompactPose Pose;
	Pose.SetBoneContainer(&Bones);
	Pose.ResetToRefPose();
	const FCompactPoseBoneIndex HeadIndex = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh.GetBoneIndex(Head)));
	const FTransform Original = Pose[HeadIndex];
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 0.f);
	TestTrue(TEXT("Alpha zero bypasses"), Original.Equals(Pose[HeadIndex]));
	FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, 1.f);
	TestTrue(TEXT("Pose rotated"), !Original.GetRotation().Equals(Pose[HeadIndex].GetRotation()));
	TestTrue(TEXT("Translation preserved"), Original.GetTranslation().Equals(Pose[HeadIndex].GetTranslation()));
	Calc.Sample(1.4, Config.MaxBoneAngle, Rotations);
	TestTrue(TEXT("Rest pose after recovery"), Direct.IsEmpty());

	// Measure the final component-space pose, including joints without a direct impulse.
	auto* Custom = NewObject<UWcBoneHitReactionConfig>();
	const FName Spine = TEXT("spine_02"), Child = TEXT("spine_03"), Chest = TEXT("spine_04");
	Custom->Regions = {
		{{Spine}, {{Spine, 1.f}}, 12.f, .3f},
		{{Head}, {{Spine, 1.f}}, 12.f, .3f}
	};
	auto& Waist = Custom->Regions[0];
	auto ComponentRotation = [&](FName Name)
	{
		FQuat Q = FQuat::Identity;
		for (auto Id = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh.GetBoneIndex(Name)));
			Id.IsValid(); Id = Pose.GetParentBoneIndex(Id))
			Q = Pose[Id].GetRotation() * Q;
		return Q.GetNormalized();
	};
	auto Evaluate = [&](FName Name, float Alpha = 1.f, float Limit = 90.f)
	{
		Calc.Sample(.03, Limit, Rotations);
		Pose.ResetToRefPose();
		const FQuat Before = ComponentRotation(Name);
		FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, Alpha);
		return (ComponentRotation(Name) * Before.Inverse()).GetNormalized();
	};
	auto Strike = [&](FName HitBone, FVector Direction)
	{
		Calc.AddHit(Mesh, *Custom, HitBone, Mesh.GetBoneLocation(Spine), Direction, EHitImpact::Medium, 0.);
	};
	Strike(Spine, Force);
	const FQuat Full = Evaluate(Spine);
	TestTrue(TEXT("Default inheritance reaches head"), Full.GetAngle() > .05 && Full.Equals(Evaluate(Head), 1.e-6));
	Calc.Reset();
	Waist.InheritanceOverrides = {{Child, .5f}, {Chest, .5f}, {TEXT("missing"), 0.f}};
	Strike(Spine, Force);
	TestTrue(TEXT("Two half overrides multiply"), FQuat::Slerp(FQuat::Identity, Full, .25).Equals(Evaluate(Head), 1.e-6));
	TestTrue(TEXT("Alpha scales compensation too"), FQuat::Slerp(FQuat::Identity, Full, .25).Equals(Evaluate(Child, .5f), 1.e-6));
	Calc.Reset();
	Waist.InheritanceOverrides = {{Child, 0.f}};
	Strike(Spine, Force);
	TestTrue(TEXT("Block preserves upstream rotation"), Evaluate(Spine).Equals(Full, 1.e-6));
	TestTrue(TEXT("Block preserves head orientation under limit"), Evaluate(Head, .6f, 3.f).IsIdentity(1.e-6));
	Strike(Head, FVector::RightVector);
	const FQuat Mixed = Evaluate(Head);
	Calc.Reset();
	Strike(Head, FVector::RightVector);
	TestTrue(TEXT("Same source joint, only the blocked hit is removed"), Mixed.Equals(Evaluate(Head), 1.e-6));
	Calc.Reset();
	Waist.Links.Add({Child, .5f});
	Strike(Spine, Force);
	const FQuat Own = Evaluate(Head);
	TestTrue(TEXT("Blocking joint still reacts"), Own.GetAngle() > .01);
	Calc.Reset();
	Waist.Links.RemoveAt(0);
	Strike(Spine, Force);
	TestTrue(TEXT("Only child's own motion reaches head"), Own.Equals(Evaluate(Head), 1.e-6));
	Calc.Reset();
	Waist.Links = {{Spine, 1.f}, {Child, .5f}};
	Waist.InheritanceOverrides = {{TEXT("neck_01"), 0.f}};
	Calc.AddHit(Mesh, *Custom, Spine, Point + FVector(7., -6., 0.), FVector(1., .2, -.4), EHitImpact::Medium, 0.);
	TestTrue(TEXT("Neck cancels multiple ancestor rotations"), Evaluate(Head).IsIdentity(1.e-6));
	TestTrue(TEXT("Sibling arm is unaffected by neck override"), Evaluate(TEXT("hand_l")).Equals(Evaluate(Chest), 1.e-6)
		&& !Evaluate(Chest).IsIdentity(1.e-6));
	Calc.Sample(1., 90.f, Rotations);
	TestTrue(TEXT("No stale inheritance after recovery"), Direct.IsEmpty() && Rotations.Removed.IsEmpty());

	// A moving input (including non-unit scale) guards against anchoring to ref pose or world space.
	auto Joint = [&](FName Name)
	{
		auto Id = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh.GetBoneIndex(Name)));
		FTransform CS = Pose[Id];
		for (Id = Pose.GetParentBoneIndex(Id); Id.IsValid(); Id = Pose.GetParentBoneIndex(Id)) CS *= Pose[Id];
		return CS;
	};
	auto Apply = [&](float Alpha = 1.f, float Limit = 90.f)
	{
		Pose.ResetToRefPose();
		Pose[FCompactPoseBoneIndex(0)] = FTransform(FRotator(5., 27., 0.), FVector(35., 25., -10.), FVector(1.3));
		Calc.Sample(.03, Limit, Rotations);
		FWcBoneHitReactionCaculate::ApplyToPose(Pose, Rotations, Alpha);
	};
	Apply();
	const auto BaseHead = Joint(Head), BaseChest = Joint(Chest), BaseChild = Joint(Child);
	Waist.Links = {{Spine, 1.f}};
	auto PositionTrial = [&](TArray<FWcBoneHitInheritance> Rules)
	{
		Calc.Reset();
		Waist.InheritanceOverrides = MoveTemp(Rules);
		Strike(Spine, Force);
		Apply();
	};
	PositionTrial({});
	const auto MovingChest = Joint(Chest);
	TestTrue(TEXT("Free parent moves chest"), !MovingChest.GetLocation().Equals(BaseChest.GetLocation(), .1));
	PositionTrial({{Chest, 1.f, 0.f}});
	TestTrue(TEXT("Position-only lock retains rotation"), Joint(Chest).GetLocation().Equals(BaseChest.GetLocation(), 1.e-5) &&
		Joint(Chest).GetRotation().Equals(MovingChest.GetRotation(), 1.e-6));
	PositionTrial({{Chest, 1.f, .5f}});
	TestTrue(TEXT("Half displacement is linear in component space"), Joint(Chest).GetLocation().Equals(
		FMath::Lerp(BaseChest.GetLocation(), MovingChest.GetLocation(), .5), 1.e-5));
	PositionTrial({{Child, 1.f, .5f}});
	const auto WithFirstGate = Joint(Chest);
	PositionTrial({{Chest, 1.f, .25f}, {Child, 1.f, .5f}});
	TestTrue(TEXT("Second gate filters remaining displacement"), Joint(Chest).GetLocation().Equals(
		FMath::Lerp(BaseChest.GetLocation(), WithFirstGate.GetLocation(), .25), 1.e-5));
	PositionTrial({{Child, 0.f, 0.f}});
	Apply(.6f, 3.f);
	TestTrue(TEXT("Full lock restores animated subtree under alpha and limit"), Joint(Head).Equals(BaseHead, 1.e-5) &&
		Joint(Child).Equals(BaseChild, 1.e-5));
	Apply(0.f);
	TestTrue(TEXT("No residual offset at zero alpha"), Joint(Chest).Equals(BaseChest, 1.e-5));
	Strike(Head, FVector::RightVector);
	Apply();
	const FTransform LockedAndFree = Joint(Head);
	Calc.Reset();
	Strike(Head, FVector::RightVector);
	Apply();
	TestTrue(TEXT("Full lock preserves the independent hit from the same source"), Joint(Head).Equals(LockedAndFree, 1.e-5) &&
		!Joint(Head).GetLocation().Equals(BaseHead.GetLocation(), .1));
	const FTransform OnlySecondHit = Joint(Chest);
	Waist.InheritanceOverrides = {{Chest, 1.f, .5f}};
	Strike(Spine, Force);
	Apply();
	const FTransform Blended = Joint(Chest);
	Calc.Reset();
	Waist.InheritanceOverrides.Reset();
	Strike(Spine, Force);
	Strike(Head, FVector::RightVector);
	Apply();
	TestTrue(TEXT("Partial lock interpolates two evaluated poses"), Blended.GetLocation().Equals(
		FMath::Lerp(OnlySecondHit.GetLocation(), Joint(Chest).GetLocation(), .5), 1.e-5));
	const auto BothHits = Joint(Chest);
	Custom->Regions[1].InheritanceOverrides = {{Chest, 1.f, .75f}};
	PositionTrial({{Chest, 1.f, .25f}});
	Strike(Head, FVector::RightVector);
	Apply();
	const auto TwoWeights = Joint(Chest);
	TestTrue(TEXT("Overlapping position weights blend evaluated subsets"), TwoWeights.GetLocation().Equals(
		BothHits.GetLocation() * .25 + OnlySecondHit.GetLocation() * .5 + BaseChest.GetLocation() * .25, 1.e-5));
	Calc.Reset();
	Strike(Head, FVector::RightVector);
	Strike(Spine, Force);
	Apply();
	TestTrue(TEXT("Position weights are order-independent"), Joint(Chest).Equals(TwoWeights, 1.e-5));
	Custom->Regions[1].InheritanceOverrides.Reset();
	PositionTrial({{TEXT("neck_01"), 0.f, 0.f}});
	const auto FreeHand = Joint(TEXT("hand_l"));
	TestTrue(TEXT("Head position lock"), Joint(Head).Equals(BaseHead, 1.e-5));
	PositionTrial({});
	TestTrue(TEXT("Sibling unaffected by position lock"), Joint(TEXT("hand_l")).Equals(FreeHand, 1.e-5));
	PositionTrial({{Child, 1.f, .2f}});
	Calc.Sample(1., 90.f, Rotations);
	TestTrue(TEXT("Position layers expire"), Rotations.PositionLayers.IsEmpty());

	// 测试世界未执行关卡初始化，按游戏顺序先激活组件再分发 BeginPlay。
	if (!Victim->IsActorInitialized()) Victim->InitializeComponents();
	Victim->DispatchBeginPlay();
	TestTrue(TEXT("Component auto-activated"), Victim->BoneHitReactionComponent->IsActive());
	TestTrue(TEXT("Bound to victim"), Victim->DamageHitProcessComponent->OnHitReaction.IsBound());
	FDamageHitContext Context;
	Context.Hit = FHitResult(Victim, &Mesh, Point, -Force);
	Context.Hit.BoneName = Head;
	Context.Hit.TraceStart = Point - Force * 10.0;
	Context.Hit.TraceEnd = Point;
	TestTrue(TEXT("Hit target"), Context.Hit.GetActor() == Victim);
	Context.BaseDamage = 0.f;
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	World->TimeSeconds += .03;
	Victim->BoneHitReactionComponent->GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Accepted hit reaches local pose snapshot"), Direct.Contains(Head));
	const FVector NormalAt30ms = Direct.FindRef(Head, FVector::ZeroVector);
	auto& Reaction = *Victim->BoneHitReactionComponent;
	Reaction.ResetReactions();
	TestFalse(TEXT("Character time is the default"), Reaction.bUseWorldTime);
	TestFalse(TEXT("Reset stops the clock tick"), Reaction.IsComponentTickEnabled());

	// 不采样动画的两帧分别按 0.5 和 0.25 倍速运行，共推进 30 ms。
	Victim->CustomTimeDilation = .5f;
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	TestTrue(TEXT("Hit starts the clock tick"), Reaction.IsComponentTickEnabled());
	World->TimeSeconds += .04;
	Reaction.TickComponent(.02f, LEVELTICK_All, &Reaction.PrimaryComponentTick);
	Victim->CustomTimeDilation = .25f;
	World->TimeSeconds += .04;
	Reaction.TickComponent(.01f, LEVELTICK_All, &Reaction.PrimaryComponentTick);
	Reaction.GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Character time integrates changing dilation across skipped poses"),
		Direct.FindRef(Head, FVector::ZeroVector).Equals(NormalAt30ms, 1.e-6));
	Victim->CustomTimeDilation = 0.f;
	World->TimeSeconds += .4;
	Reaction.GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Frozen character keeps its pose"), Direct.FindRef(Head, FVector::ZeroVector).Equals(NormalAt30ms, 1.e-6));
	Reaction.bUseWorldTime = true;
	Reaction.GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Switching clocks in the same frame preserves the pose"),
		Direct.FindRef(Head, FVector::ZeroVector).Equals(NormalAt30ms, 1.e-6));
	World->TimeSeconds += .4;
	Reaction.TickComponent(0.f, LEVELTICK_All, &Reaction.PrimaryComponentTick);
	TestFalse(TEXT("World time finishes the reaction even on a frozen character"), Reaction.IsComponentTickEnabled());
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	World->TimeSeconds += .03;
	Reaction.GetPoseSnapshot(Rotations);
	TestTrue(TEXT("World time ignores character dilation"), Direct.FindRef(Head, FVector::ZeroVector).Equals(NormalAt30ms, 1.e-6));
	Reaction.ResetReactions();
	Victim->CustomTimeDilation = 1.f;
	Reaction.bUseWorldTime = false;
	Victim->DamageHitProcessComponent->bInvulnerable = true;
	Victim->DamageHitProcessComponent->ProcessHit(Context);
	World->TimeSeconds += .03;
	Victim->BoneHitReactionComponent->GetPoseSnapshot(Rotations);
	TestTrue(TEXT("Reset and rejected hit leave no motion"), Direct.IsEmpty());
	return true;
}

#endif
