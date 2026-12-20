#pragma once

#include "Widgets/SLeafWidget.h"

class SWcSkillViewport;
class UAnimMontage;
class IDetailsView;
struct FAnimNotifyEvent;

/** 直接编辑蒙太奇通知，播放位置由预览视口统一维护。 */
class SWcSkillTimeline : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SWcSkillTimeline) {}
		SLATE_ARGUMENT(TSharedPtr<SWcSkillViewport>, Viewport)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	TSharedRef<SWidget> MakeDetailsPanel();
	TSharedRef<SWidget> MakeSidebar();
	TSharedRef<SWidget> MakeToolbar();
	static void ClearClipboard();
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent& Event) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(600, 210); }
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	friend class FWcSkillViewportTest;
	static constexpr float LabelWidth = 164.f;
	static constexpr float RowHeight = 30.f;
	enum class EKind { Section, Segment, Notify, State };
	struct FItem
	{
		EKind Kind;
		int32 Row;
		float Start;
		float End;
		FString Name;
		FGuid Guid;
		FLinearColor Tint = FLinearColor::White;
		int32 Lane = INDEX_NONE;
		float Left = 0.f;
		float Right = 0.f;
		float LabelX = 0.f;
		float LabelEnd = 0.f;
	};

	enum class EDrag { None, Scrub, Move, Start, End };
	EDrag Drag = EDrag::None;
	FGuid Selected;
	int32 NotifyBase = 0;
	float GrabTime = 0.f;
	FVector2D GrabScreenPosition = FVector2D::ZeroVector;
	bool bDragStarted = false;
	struct FPan
	{
		float InitialOffset;
		float Time;
		int32 Track;
		FGuid Hit;
	};
	TOptional<FPan> Pan;
	FItem Original{};
	FItem Pending{};
	TSharedPtr<IDetailsView> Details;
	TWeakObjectPtr<UObject> DetailsObject;
	bool CanEdit() const;
	FAnimNotifyEvent* FindSelected() const;
	void Select(FGuid Guid);
	void UpdateDetails();
	void PublishChanges();
	void AddNotify(UClass* Type, float Time, int32 Track);
	void DeleteSelected();
	void SetTiming(float Start, float Duration, int32 Track);
	enum class ETimingField { Start, Duration, End };
	TWeakPtr<SWidget> TimingInputs[3];
	bool bTimingFrames = false;
	TOptional<float> TimingValue(ETimingField Field) const;
	void CommitTiming(ETimingField Field, float Value);
	void ShowMenu(const FPointerEvent& Event, float Time, int32 Track);
	void FillPicker(class FMenuBuilder& Menu, UClass* Base, float Time, int32 Track);
	void FillFavoritePicker(FMenuBuilder& Menu, UClass* Base);
	static FText NotifyDisplayName(const FAnimNotifyEvent& Event);
	static UClass* NotifyType(const FAnimNotifyEvent& Event);
	bool IsFavorite(const FString& Path) const;
	void SetFavorite(FString Path, bool bEnabled);
	void RefreshFavorites();
	TSharedPtr<class SVerticalBox> FavoriteRows;
	bool bShowFavorites = false;
	// 显示行映射回真实轨道，分行不会改变 Montage 的 TrackIndex。
	TArray<int32> LaneRows;
	TArray<int32> Counts;
	int32 RevealRow = INDEX_NONE;
	FGuid Hovered;
	void LayoutItems(float Width);
	int32 LaneAt(float Y) const;
	int32 RowAt(float Y) const;
	const FItem* HitNotify(int32 Lane, float X) const;
	virtual void OnMouseLeave(const FPointerEvent& Event) override;
	void UpdateDrag(float Time, int32 Row);
	void UpdatePointerDrag(const FGeometry& Geometry, const FPointerEvent& Event);
	void CommitDrag();
	void OnDetailsEdited(const struct FPropertyChangedEvent& Change);
	double FramesPerSecond() const;
	float Snap(float Time) const;
	void StepFrame(int32 Direction);
	void JumpTo(float Time);
	void FocusSelection();
	void CopySelected();
	void Paste(float Time, int32 Track);
	void DuplicateSelected();
	void CloneNotify(const FAnimNotifyEvent& From, float Time, int32 Track);
	bool TrackEditable(int32 Track) const;
	bool TrackHidden(int32 Track) const;
	int32 ResolveTrack(int32 Preferred, float Start, FGuid Ignore = FGuid());
	FName NewTrackName() const;
	void InsertTrack(int32 Index);
	void RemoveTrack(int32 Index);
	void MoveTrack(int32 Index, int32 Direction);
	void RenameTrack(int32 Index, FName Name);
	void AddTrackMenu(class FMenuBuilder& Menu, int32 Index);
	TSet<FName> LockedTracks;
	TSet<FName> HiddenTracks;
	int32 ActiveTrack = 0;
	bool bSnap = false;
	bool bCopyDrag = false;
	void RefreshTracks(UAnimMontage* Montage);
	float TimeAt(float X, float Width) const;
	void Scrub(float X, float Width);
	TWeakPtr<SWcSkillViewport> Viewport;
	TWeakObjectPtr<UAnimMontage> Source;
	TArray<FString> Rows;
	TArray<FItem> Items;
	float Length = 0.f;
	float Zoom = 1.f;
	float Offset = 0.f;
	int32 FirstRow = 0;
};
