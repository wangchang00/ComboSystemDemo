#include "SBoneHitViewport.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/SkeletalMesh.h"
#include "SceneView.h"
#include "Widgets/SViewport.h"

void SBoneHitViewport::SetContact(FName Name, FVector Local)
{
	ContactBone = Name;
	LocalContact = Name.IsNone() ? FVector::ZeroVector : Local;
	PickMessage.Reset();
}

bool SBoneHitViewport::Pick(const FVector& Origin, const FVector& Ray)
{
	if (!GetModel() || !Source->GetPhysicsAsset() || Source->Bodies.IsEmpty())
	{
		PickMessage = TEXT("无可用 Physics Asset 碰撞体，请从骨骼树选择");
		return false;
	}
	// Query the visible pose, not the hidden pre-impact mesh. Only kinematic body
	// transforms change. The source animation remains frozen for the next AddHit.
	Source->UpdateKinematicBonesToAnim(Result->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics,
		false, EAllowKinematicDeferral::DisallowDeferral);
	FHitResult Hit;
	if (!Source->LineTraceComponent(Hit, Origin, Origin + Ray.GetSafeNormal() * 100000., FCollisionQueryParams::DefaultQueryParam)
		|| Hit.BoneName.IsNone())
	{
		PickMessage = TEXT("未命中碰撞体，保留上次命中点");
		return false;
	}
	const int32 Index = Source->GetBoneIndex(Hit.BoneName);
	if (Index == INDEX_NONE || !OnPick.IsBound()) return false;
	const FVector Local = Result->GetBoneTransform(Index).InverseTransformPosition(Hit.ImpactPoint);
	if (!OnPick.Execute(Hit.BoneName, Local))
	{
		PickMessage = Hit.BoneName.ToString() + TEXT(" 及其父级未配置受击部位");
		return false;
	}
	if (!bHold && Preview.Duration > 0.)
	{
		Seek(0.);
		bPlaying = true;
	}
	return true;
}

FText SBoneHitViewport::ContactLabel() const
{
	if (!PickMessage.IsEmpty() || !bValidPoint) return HitStatus();
	return FText::FromString(HasContact() ? TEXT("模型接触点") : TEXT("单击模型指定落点"));
}

FText SBoneHitViewport::HitStatus() const
{
	if (!PickMessage.IsEmpty()) return FText::FromString(PickMessage);
	if (!bValidPoint) return FText::FromString(TEXT("请选择有效命中骨骼"));
	const FString Anchor = HasContact()
		? FString::Printf(TEXT("接触点偏移 (%.1f, %.1f, %.1f) cm"), LocalContact.X, LocalContact.Y, LocalContact.Z)
		: FString(TEXT("骨骼原点"));
	return FText::FromString(FString::Printf(TEXT("%s    ·    受力方向 (%.2f, %.2f, %.2f)"),
		*Anchor, ForceDirection.X, ForceDirection.Y, ForceDirection.Z));
}

// Project the simulation's 3D vectors to the HUD so internal joints stay legible
// through the mesh and the gizmo has a constant pixel width at any zoom.
struct SBoneHitViewport::FHitOverlay
{
	const FSceneView& View;
	FCanvas& Canvas;

	bool Project(const FVector& P, FVector2D& Pixel) const
	{
		const FVector4 Clip = View.WorldToScreen(P);
		return Clip.W > 0. && View.ScreenToPixel(Clip, Pixel);
	}

	void Stroke(FVector2D A, FVector2D B, FLinearColor Color, float Width) const
	{
		FCanvasLineItem LineItem(A, B);
		LineItem.SetColor(Color);
		LineItem.LineThickness = Width;
		Canvas.DrawItem(LineItem);
	}

	void Line(FVector Start, FVector End, FLinearColor Color, float Width) const
	{
		FVector2D A, B;
		if (Project(Start, A) && Project(End, B)) Stroke(A, B, Color, Width);
	}

	void Dot(FVector P, FLinearColor Color, float Radius) const
	{
		FVector2D Pixel;
		if (Project(P, Pixel)) Canvas.DrawNGon(Pixel, Color.ToFColorSRGB(), 24, Radius);
	}

	void InheritanceMarker(FVector Joint, bool bLocked, FLinearColor Color, double SideOffset) const
	{
		FVector2D P;
		if (!Project(Joint, P)) return;
		const FVector2D C = P + FVector2D(SideOffset, -6.);
		Stroke(P, C, Color, 1.f);
		Canvas.DrawNGon(C, FColor(12, 32, 44), 24, 10.f);
		if (bLocked)
		{
			Canvas.DrawTile(C.X - 5., C.Y - 1., 10., 7., 0., 0., 1., 1., Color, nullptr, false);
			Stroke(C + FVector2D(-3., -1.), C + FVector2D(-3., -5.), Color, 2.f);
			Stroke(C + FVector2D(-3., -5.), C + FVector2D(3., -5.), Color, 2.f);
			Stroke(C + FVector2D(3., -5.), C + FVector2D(3., -1.), Color, 2.f);
		}
		else
		{
			for (double Side : {-6., 6.})
			{
				Stroke(C + FVector2D(Side, 0.), C + FVector2D(0., 6.), Color, 2.f);
				Stroke(C + FVector2D(Side, 0.), C + FVector2D(0., -6.), Color, 2.f);
			}
		}
	}

	void Arrow(FVector Start, FVector End, FLinearColor Color, double Tip, float Width) const
	{
		FVector2D A, B;
		if (!Project(Start, A) || !Project(End, B)) return;
		const FVector2D Dir = (B - A).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		Tip = FMath::Min(Tip, FVector2D::Distance(A, B) * .45);
		Stroke(A, B, Color, Width);
		Stroke(B, B - Dir * Tip + Side * Tip * .5, Color, Width);
		Stroke(B, B - Dir * Tip - Side * Tip * .5, Color, Width);
	}
};

void SBoneHitViewport::DrawOverlay(const FSceneView& View, FCanvas& Canvas)
{
	if (Canvas.IsHitTesting()) return;
	HandleUV.Reset();
	if (!Result || !GetModel()) return;
	const FHitOverlay Draw{View, Canvas};
	if (bShowBones || bShowAffected || !Selected.IsEmpty())
	{
		const auto& Ref = GetModel()->GetRefSkeleton();
		const auto& Pose = Result->GetComponentSpaceTransforms();
		if (Pose.Num() != Ref.GetNum()) return;
		const FLinearColor Gold(1.f, .55f, .04f);
		for (int32 Index = 0; Index < Pose.Num(); ++Index)
		{
			const int32 Parent = Ref.GetParentIndex(Index);
			const FName Name = Ref.GetBoneName(Index);
			const bool bPicked = Selected.Contains(Name);
			if (bPicked) Draw.Dot(Pose[Index].GetLocation(), Gold, 4.f);
			const auto* Row = Preview.Readings.FindByPredicate([Name](const auto& R) { return R.Bone == Name; });
			const bool bAffected = bShowAffected && Row && Preview.Joints.Contains(Name);
			if (Parent == INDEX_NONE || (!bPicked && !bShowBones && !bAffected)) continue;
			const FLinearColor Color = bAffected && Row->bAtLimit ? FLinearColor::Red :
				bPicked ? Gold : bAffected ? FLinearColor(.1f, 1.f, .55f) : FLinearColor(.48f, .65f, .9f);
			// 根到骨盆的辅助骨段横穿腿部，常规预览只标出关节。显示完整骨架时保留连线。
			if (!bShowBones && Ref.GetParentIndex(Parent) == INDEX_NONE)
			{
				Draw.Dot(Pose[Index].GetLocation(), Color, 4.f);
				continue;
			}
			Draw.Line(Pose[Parent].GetLocation(), Pose[Index].GetLocation(), Color,
				bPicked ? 3.f : bAffected ? 2.f : 1.f);
		}
	}
	if (!bValidPoint) return;
	// Keep the anchor on the original pose while the drag changes the evaluated pose.
	const double Depth = FVector::DotProduct(Point - View.ViewMatrices.GetViewOrigin(), View.GetViewDirection());
	if (Depth <= 0.) return;
	const double Scale = Depth / 350.;
	if (bShowAxes || bShowLevers || bShowAngles)
	{
		for (const auto& Row : Preview.Readings)
		{
			if (!Selected.IsEmpty() && !Selected.Contains(Row.Bone)) continue;
			const auto* Joint = Preview.Joints.Find(Row.Bone);
			if (!Joint) continue;
			const FVector Pivot = Source->GetBoneLocation(Row.Bone);
			if (bShowLevers)
			{
				Draw.Line(Pivot, Pivot + Joint->Lever, FLinearColor(1.f,.32f,.015f), 3.f);
			}
			const FVector Axis = Source->GetComponentTransform().TransformVectorNoScale(Joint->Axis);
			if (Axis.IsNearlyZero()) continue;
			if (bShowAxes)
			{
				Draw.Arrow(Pivot, Pivot + Axis * (17. * Scale), FLinearColor(.015f,.36f,1.f), 7., 2.f);
			}
			if (bShowAngles && !FMath::IsNearlyZero(Row.SignedRadians))
			{
				FVector U, V;
				Axis.FindBestAxisVectors(U, V);
				const FVector Arm = FVector::VectorPlaneProject(Joint->Lever, Axis).GetSafeNormal(UE_SMALL_NUMBER, U) * (19. * Scale);
				const FLinearColor Purple(.82f,.12f,1.f);
				FVector Prev = Pivot + Arm;
				Draw.Line(Pivot, Prev, Purple, 1.f);
				for (int32 Step = 1; Step <= 8; ++Step)
				{
					const FVector Next = Pivot + FQuat(Axis, Row.SignedRadians * Step / 8.).RotateVector(Arm);
					Draw.Line(Prev, Next, Purple, 3.f);
					Prev = Next;
				}
				Draw.Line(Pivot, Prev, Purple, 1.f);
				Draw.Dot(Prev, Purple, 2.f);
			}
		}
	}
	if (bShowDirection)
	{
		const FLinearColor Red(1.f, .035f, .02f);
		const FVector Tail = Point - ForceDirection * (48. * Scale);
		FVector2D Pixel;
		if (Draw.Project(Tail, Pixel))
		{
			HandleUV = Pixel / FVector2D(View.UnscaledViewRect.Size());
			Draw.Arrow(Tail, Point, Red, 15., 3.f);
			Draw.Dot(Tail, FLinearColor::White, 10.f);
			Draw.Dot(Tail, Red, bDragging ? 6.f : 8.f);
		}
	}
	if (bShowPoint)
	{
		Draw.Dot(Point, FLinearColor(.07f,.025f,.01f), 5.f);
		Draw.Dot(Point, FLinearColor(1.f,.78f,.025f), 4.f);
	}
	if (bShowInheritance || bShowPosition)
	{
		const FLinearColor Orange(1.f,.4f,.04f);
		for (const auto& Row : Preview.Readings)
		{
			if (!Row.bOverride || Row.bMissing) continue;
			const FVector Joint = Result->GetBoneLocation(Row.Bone);
			if (bShowPosition && Row.CorrectionDistance >= .005)
			{
				for (int32 I = 0; I < 10; I += 2)
					Draw.Line(FMath::Lerp(Row.ParentPoint, Row.UncorrectedPoint, I / 10.),
						FMath::Lerp(Row.ParentPoint, Row.UncorrectedPoint, (I + 1) / 10.), FLinearColor::White, 1.5f);
				if (FMath::Abs(Row.LengthChange) >= .005)
					Draw.Line(Row.ParentPoint, Joint, Row.LengthChange > 0. ? FLinearColor::Red : FLinearColor(.06f,.4f,1.f), 2.f);
				Draw.Dot(Row.UncorrectedPoint, FLinearColor::White, 2.f);
				Draw.Arrow(Row.UncorrectedPoint, Joint, Orange, 6., 2.f);
			}
			if (!bShowInheritance) continue;
			if (Row.InheritWeight == 0.f && Row.PositionWeight == 0.f)
				Draw.InheritanceMarker(Joint, true, FLinearColor::White, 24.);
			else
			{
				if (Row.InheritWeight < 1.f) Draw.InheritanceMarker(Joint, Row.InheritWeight == 0.f, FLinearColor(.09f,.85f,1.f), 24.);
				if (Row.PositionWeight < 1.f) Draw.InheritanceMarker(Joint, Row.PositionWeight == 0.f, Orange, -24.);
			}
		}
	}
}

FReply SBoneHitViewport::OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::LeftMouseButton && !Event.IsAltDown() &&
		!Event.IsControlDown() && !Event.IsShiftDown() && bShowDirection && HandleUV.IsSet())
	{
		const FGeometry& Area = ViewportWidget->GetCachedGeometry();
		const FVector2D Cursor = Area.AbsoluteToLocal(Event.GetScreenSpacePosition());
		const FVector2D Center = HandleUV.GetValue() * FVector2D(Area.GetLocalSize());
		if (FVector2D::Distance(Cursor, Center) <= 13.)
		{
			DragStart = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition());
			DragCamera = Client->GetViewRotation();
			DragSource = DragCamera.UnrotateVector(-ForceDirection);
			bDragging = true;
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
	}
	return SEditorViewport::OnPreviewMouseButtonDown(Geometry, Event);
}

FVector SBoneHitViewport::DragDirection(FVector2D Delta) const
{
	// Rotate the arrow tail on a sphere about the contact. Horizontal motion
	// traverses both hemispheres, vertical motion controls elevation.
	FRotator Angles = DragSource.Rotation();
	Angles.Yaw += (DragSource.X < 0. ? -1. : 1.) * Delta.X * .55;
	Angles.Pitch = FMath::Clamp(Angles.Pitch - Delta.Y * .55, -90., 90.);
	return -DragCamera.RotateVector(Angles.Vector()).GetSafeNormal();
}

FReply SBoneHitViewport::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging) return SEditorViewport::OnMouseMove(Geometry, Event);
	OnDirection.ExecuteIfBound(DragDirection(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) - DragStart));
	return FReply::Handled();
}

FReply SBoneHitViewport::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!bDragging || Event.GetEffectingButton() != EKeys::LeftMouseButton)
		return SEditorViewport::OnMouseButtonUp(Geometry, Event);
	bDragging = false;
	return FReply::Handled().ReleaseMouseCapture();
}

void SBoneHitViewport::OnMouseCaptureLost(const FCaptureLostEvent& Event)
{
	bDragging = false;
	SEditorViewport::OnMouseCaptureLost(Event);
}
