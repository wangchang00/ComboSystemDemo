#include "SBoneHitPanel.h"

#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "IDetailsView.h"
#include "ISinglePropertyView.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyEditorModule.h"
#include "PropertyPath.h"
#include "SBoneHitTree.h"
#include "SBoneHitViewport.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SNumericEntryBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SSearchableComboBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/Text/STextBlock.h"

FText SBoneHitPanel::Text(const TCHAR* Value) const { return FText::FromString(Value); }

TSharedRef<SWidget> SBoneHitPanel::Label(const TCHAR* Value) const
{
	return SNew(STextBlock).Text(Text(Value)).ColorAndOpacity(FSlateColor::UseSubduedForeground());
}

TSharedRef<SWidget> SBoneHitPanel::Choice(const TCHAR* Value, TFunction<bool()> IsSelected, TFunction<void()> Select) const
{
	return SNew(SCheckBox)
		.Style(FAppStyle::Get(), "ToggleButtonCheckbox")
		.Padding(FMargin(3, 3)).HAlign(HAlign_Center)
		.IsChecked_Lambda([IsSelected] { return IsSelected() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([Select](ECheckBoxState) { Select(); })
		[ SNew(STextBlock).Text(Text(Value)).Justification(ETextJustify::Center) ];
}

FArrayProperty* SBoneHitPanel::RegionsProperty() const
{
	return FindFProperty<FArrayProperty>(UWcBoneHitReactionConfig::StaticClass(),
		GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, Regions));
}

void SBoneHitPanel::Construct(const FArguments&, UWcBoneHitReactionConfig* InConfig)
{
	Config = InConfig;
	FDetailsViewArgs Args;
	Args.bHideSelectionTip = true;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Details = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
	Details->SetIsPropertyVisibleDelegate(FIsPropertyVisible::CreateLambda([](const FPropertyAndParent& Field)
	{
		return !Field.Property.HasAnyPropertyFlags(CPF_EditorOnly);
	}));
	Details->SetObject(InConfig);
	View = SNew(SBoneHitViewport);
	View->OnPick.BindSP(this, &SBoneHitPanel::PickContact);
	View->OnDirection.BindSP(this, &SBoneHitPanel::SetDirection);
	ChildSlot
	[
		SNew(SSplitter).PhysicalSplitterHandleSize(5.f).HitDetectionSplitterHandleSize(8.f)
		+ SSplitter::Slot().Value(.245f).MinSize(240.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SExpandableArea).AreaTitle(Text(TEXT("预览姿势")))
				.HeaderPadding(FMargin(8, 6)).Padding(FMargin(8, 2))
				.BodyContent()[PreviewSettings()]
			]
			+ SVerticalBox::Slot().FillHeight(1)[SkeletonPanel()]
		]
		+ SSplitter::Slot().Value(.415f).MinSize(390.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)[Selectors()]
			+ SVerticalBox::Slot().FillHeight(1)[View.ToSharedRef()]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)[ForceControls()]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 6)[Transport()]
		]
		+ SSplitter::Slot().Value(.34f).MinSize(330.f)
		[
			SNew(SSplitter).Orientation(Orient_Vertical)
			+ SSplitter::Slot().Value(.62f).MinSize(140.f)[Details.ToSharedRef()]
			+ SSplitter::Slot().Value(.38f).MinSize(108.f)[ReadingsPanel()]
		]
	];
	FCoreUObjectDelegates::OnObjectPropertyChanged.AddSP(this, &SBoneHitPanel::OnChanged);
	SelectRegion(0);
}

SBoneHitPanel::~SBoneHitPanel()
{
	FCoreUObjectDelegates::OnObjectPropertyChanged.RemoveAll(this);
}

FText SBoneHitPanel::RegionName(int32 Index) const
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Index)) return FText::FromString(TEXT("无部位"));
	const auto& Bones = Config->Regions[Index].HitBones;
	const FName First = Bones.IsEmpty() ? NAME_None : Bones[0];
	static const TMap<FName, FString> Names = {
		{TEXT("head"), TEXT("头颈")}, {TEXT("spine_05"), TEXT("胸部")}, {TEXT("spine_02"), TEXT("腰部")},
		{TEXT("pelvis"), TEXT("骨盆")}, {TEXT("clavicle_l"), TEXT("左肩")}, {TEXT("clavicle_r"), TEXT("右肩")},
		{TEXT("lowerarm_l"), TEXT("左前臂")}, {TEXT("lowerarm_r"), TEXT("右前臂")},
		{TEXT("thigh_l"), TEXT("左大腿")}, {TEXT("thigh_r"), TEXT("右大腿")},
		{TEXT("calf_l"), TEXT("左小腿")}, {TEXT("calf_r"), TEXT("右小腿")}
	};
	const FString Name = Names.FindRef(First, First.IsNone() ? FString(TEXT("未配置")) : First.ToString());
	return FText::FromString(FString::Printf(TEXT("[%d]  %s"), Index, *Name));
}

TSharedRef<SWidget> SBoneHitPanel::RegionMenu()
{
	FMenuBuilder Menu(true, nullptr);
	if (Config.IsValid())
	{
		for (int32 Index = 0; Index < Config->Regions.Num(); ++Index)
		{
			Menu.AddMenuEntry(RegionName(Index), FText(), FSlateIcon(),
				FUIAction(FExecuteAction::CreateSP(this, &SBoneHitPanel::SelectRegion, Index)));
		}
	}
	return Menu.MakeWidget();
}

void SBoneHitPanel::UpdateBoneOptions()
{
	// 仅在映射变化时更新列表，调参数或改变来向不会丢失当前搜索项。
	const bool bValidRegion = Config.IsValid() && Config->Regions.IsValidIndex(Region);
	if (bValidRegion && CachedHitBones == Config->Regions[Region].HitBones) return;
	BonePicker->ClearSelection();
	CachedHitBones.Reset();
	if (bValidRegion) CachedHitBones = Config->Regions[Region].HitBones;
	BoneOptions.Reset();
	TSet<FName> Seen;
	for (const FName Name : CachedHitBones)
	{
		if (Name.IsNone() || Seen.Contains(Name)) continue;
		Seen.Add(Name);
		BoneOptions.Add(MakeShared<FString>(Name.ToString()));
	}
	BonePicker->RefreshOptions();
}

void SBoneHitPanel::SelectRegion(int32 Index)
{
	Region = Index;
	Bone = NAME_None;
	View->SetContact();
	SelectionMessage.Reset();
	Refresh();
	ScrollToRegion();
}

void SBoneHitPanel::ScrollToRegion()
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Region)) return;
	auto* Array = RegionsProperty();
	FPropertyPath Path;
	Path.AddProperty(FPropertyInfo(Array));
	Path.AddProperty(FPropertyInfo(Array->Inner, Region));
	Details->ScrollPropertyIntoView(Path, true);
}

void SBoneHitPanel::OnChanged(UObject* Object, FPropertyChangedEvent& Change)
{
	if (Object != Config.Get() || !Config.IsValid()) return;
	const int32 Index = Change.GetArrayIndex(RegionsProperty());
	if (Config->Regions.IsValidIndex(Index)) Region = Index;
	Refresh();
}

void SBoneHitPanel::Refresh()
{
	if (!Config.IsValid()) return;
	View->SetBasePose(*Config);
	BoneTree->SetModel(View->GetModel());
	UpdateMissingBones();
	Region = Config->Regions.IsEmpty() ? INDEX_NONE : FMath::Clamp(Region, 0, Config->Regions.Num() - 1);
	if (Region != INDEX_NONE)
	{
		const auto& Bones = Config->Regions[Region].HitBones;
		if (Bone.IsNone() || (!Bones.Contains(Bone) && FWcBoneHitPreview::FindRegion(View->GetModel(), *Config, Bone) != Region))
		{
			Bone = Bones.IsEmpty() ? NAME_None : Bones[0];
		}
	}
	else Bone = NAME_None;
	UpdateBoneOptions();
	View->UpdateHit(*Config, Region, Bone, Direction, Impact);
	PopulateRows();
}

TSharedRef<SWidget> SBoneHitPanel::Selectors()
{
	// The driver mesh faces +Y. Directions name the attacker's side, not the push vector.
	auto Forces = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	int32 Column = 0;
	auto AddForce = [&](const TCHAR* Name, FVector Force)
	{
		Forces->AddSlot(Column++, 0)[Choice(Name, [this, Force] { return Direction.Equals(Force, .001); },
			[this, Force] { SetDirection(Force); })];
	};
	AddForce(TEXT("正面"), -FVector::RightVector);
	AddForce(TEXT("背面"), FVector::RightVector);
	AddForce(TEXT("左侧"), -FVector::ForwardVector);
	AddForce(TEXT("右侧"), FVector::ForwardVector);
	AddForce(TEXT("上挑"), FVector::UpVector);
	AddForce(TEXT("下劈"), -FVector::UpVector);

	auto Levels = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	Column = 0;
	auto AddLevel = [&](const TCHAR* Name, EHitImpact Level)
	{
		Levels->AddSlot(Column++, 0)[Choice(Name, [this, Level] { return Impact == Level; },
			[this, Level] { Impact = Level; Refresh(); })];
	};
	AddLevel(TEXT("轻击"), EHitImpact::Light);
	AddLevel(TEXT("中击"), EHitImpact::Medium);
	AddLevel(TEXT("重击"), EHitImpact::Heavy);

	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(2, 3)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0)[Label(TEXT("部位"))]
		+ SHorizontalBox::Slot().FillWidth(1)
		[
			SNew(SComboButton).OnGetMenuContent(this, &SBoneHitPanel::RegionMenu)
			.IsEnabled_Lambda([this] { return Config.IsValid() && !Config->Regions.IsEmpty(); })
			.ButtonContent()[SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this] { return RegionName(Region); })
				.ToolTipText_Lambda([this] { return RegionName(Region); })]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 5, 0)[Label(TEXT("命中"))]
		+ SHorizontalBox::Slot().FillWidth(1.35f)
		[
			SAssignNew(BonePicker, SSearchableComboBox)
			.OptionsSource(&BoneOptions).MaxListHeight(300.f).bAlwaysSelectItem(true)
			.SearchVisibility(EVisibility::Visible)
			.IsEnabled_Lambda([this] { return !BoneOptions.IsEmpty(); })
			.OnGenerateWidget_Lambda([](TSharedPtr<FString> Name)
			{
				return SNew(STextBlock).Text(FText::FromString(*Name));
			})
			.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Name, ESelectInfo::Type How)
			{
				if (How == ESelectInfo::OnNavigation || !Name || !BoneOptions.Contains(Name)) return;
				View->SetContact();
				Bone = FName(**Name);
				SelectionMessage.Reset();
				Refresh();
			})
			[
				SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this] { return Bone.IsNone() ? Text(TEXT("未配置")) : FText::FromName(Bone); })
				.ToolTipText_Lambda([this] { return FText::FromString(Bone.ToString() + TEXT("\n输入名称搜索，回车选用骨骼原点。单击模型可指定接触点。")); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0, 0, 0)
		[
			SNew(SComboButton).OnGetMenuContent(this, &SBoneHitPanel::LayerMenu)
			.ToolTipText(Text(TEXT("设置视口中的命中标记、受力和继承图层")))
			.ButtonContent()[SNew(STextBlock).Text(Text(TEXT("图层")))]
		]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(2)[Forces]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0, 0, 0)[Levels]
	];
}

bool SBoneHitPanel::PickContact(FName Name, FVector Local)
{
	if (!Config.IsValid()) return false;
	const int32 Match = FWcBoneHitPreview::FindRegion(View->GetModel(), *Config, Name);
	if (Match == INDEX_NONE) return false;
	Region = Match;
	Bone = Name;
	SelectionMessage.Reset();
	View->SetContact(Name, Local);
	Refresh();
	ScrollToRegion();
	return true;
}

void SBoneHitPanel::SetDirection(FVector Value)
{
	if (!Config.IsValid() || Value.IsNearlyZero() || Direction.Equals(Value, 1.e-6)) return;
	Direction = Value.GetSafeNormal();
	View->UpdateHit(*Config, Region, Bone, Direction, Impact);
	PopulateRows();
}

TSharedRef<SWidget> SBoneHitPanel::ForceControls()
{
	return SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
	[
		SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState State) { View->ShowOriginal(State == ECheckBoxState::Checked); })
		.ToolTipText(Text(TEXT("叠加半透明的受击前姿势")))
		[SNew(STextBlock).Text(Text(TEXT("原始姿势")))]
	]
	+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
	[
		SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		.Text(View.Get(), &SBoneHitViewport::ContactLabel)
		.ToolTipText(View.Get(), &SBoneHitViewport::HitStatus)
		.ColorAndOpacity_Lambda([this] { return View->HasPickWarning() ? FSlateColor(FLinearColor(1.f,.55f,.15f)) : FSlateColor::UseSubduedForeground(); })
	]
	+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
	[SNew(SButton).ContentPadding(FMargin(6, 3)).Text(Text(TEXT("还原原点")))
		.IsEnabled_Lambda([this] { return View->HasContact() || View->HasPickWarning(); })
		.ToolTipText(Text(TEXT("清除接触偏移，使用当前骨骼原点")))
		.OnClicked_Lambda([this] { View->SetContact(); Refresh(); return FReply::Handled(); })]
	+ SHorizontalBox::Slot().AutoWidth()
	[SNew(SButton).ContentPadding(FMargin(6, 3)).Text(Text(TEXT("重置视角")))
		.ToolTipText(Text(TEXT("让模型回到画面中央（视口内按 F）")))
		.OnClicked_Lambda([this] { View->Frame(); return FReply::Handled(); })];
}

TSharedRef<SWidget> SBoneHitPanel::LayerMenu()
{
	auto Toggles = SNew(SVerticalBox);
	auto Toggle = [&](const TCHAR* Name, const TCHAR* Tip, FLinearColor Tint, bool SBoneHitViewport::* Field)
	{
		Toggles->AddSlot().AutoHeight().Padding(6, 3)
		[
			SNew(SCheckBox).ToolTipText(Text(Tip))
			.IsChecked_Lambda([this, Field] { return (*View).*Field ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, Field](ECheckBoxState State)
			{
				(*View).*Field = State == ECheckBoxState::Checked;
				View->RefreshViewport();
			})
			[SNew(STextBlock).Text(Text(Name)).ColorAndOpacity(Tint)]
		];
	};
	Toggle(TEXT("命中点"), TEXT("黄点为基础姿势上的接触位置"), FLinearColor(1.f,.76f,.12f), &SBoneHitViewport::bShowPoint);
	Toggle(TEXT("方向"), TEXT("拖动红色圆柄，横向旋转，纵向调节仰角"), FLinearColor(1.f,.24f,.19f), &SBoneHitViewport::bShowDirection);
	Toggle(TEXT("力臂"), TEXT("从关节到命中点的有效力臂，使用实际计算长度"), FLinearColor(1.f,.47f,.12f), &SBoneHitViewport::bShowLevers);
	Toggle(TEXT("旋转轴"), TEXT("蓝色箭头为冲量旋转轴。选中骨骼后仅显示选中项的细节"), FLinearColor(.24f,.63f,1.f), &SBoneHitViewport::bShowAxes);
	Toggle(TEXT("转角"), TEXT("紫色弧线为当前帧的局部附加转角，圆点标记终点"), FLinearColor(.87f,.46f,1.f), &SBoneHitViewport::bShowAngles);
	Toggle(TEXT("受影响"), TEXT("绿色为受影响骨骼，当前帧达到上限时标红"), FLinearColor(.22f,.93f,.61f), &SBoneHitViewport::bShowAffected);
	Toggle(TEXT("继承"), TEXT("青色为旋转，橙色为位置，白锁为完全锁定。菱形表示部分继承。"), FLinearColor(.22f,.85f,1.f), &SBoneHitViewport::bShowInheritance);
	Toggle(TEXT("位置补偿"), TEXT("虚线指向补偿前位置，橙色箭头表示补偿。骨段拉长时标红，缩短时标蓝。"), FLinearColor(1.f,.57f,.17f), &SBoneHitViewport::bShowPosition);
	return SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(6)
	[
		SNew(SBox).MinDesiredWidth(168.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(5, 2)[Label(TEXT("视口图层"))]
			+ SVerticalBox::Slot().AutoHeight()[Toggles]
			+ SVerticalBox::Slot().AutoHeight().Padding(6, 6, 6, 2)
			[Label(TEXT("拖动红色圆柄调整来向"))]
		]
	];
}

TSharedRef<SWidget> SBoneHitPanel::PreviewSettings()
{
	auto& Module = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FSinglePropertyParams Params;
	Params.NamePlacement = EPropertyNamePlacement::Hidden;
	Params.bHideAssetThumbnail = true;
	auto Mesh = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewMesh), Params);
	AnimationProperty = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewAnimation), Params);
	auto Time = Module.CreateSingleProperty(Config.Get(), GET_MEMBER_NAME_CHECKED(UWcBoneHitReactionConfig, PreviewTime), Params);
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)[Label(TEXT("预览模型"))]
	+ SVerticalBox::Slot().AutoHeight()[Mesh.ToSharedRef()]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 3)[Label(TEXT("基础动画"))]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SObjectPropertyEntryBox).AllowedClass(UAnimSequence::StaticClass())
		.PropertyHandle(AnimationProperty->GetPropertyHandle()).DisplayThumbnail(false)
		.OnShouldFilterAsset_Lambda([Weak = TWeakPtr<SBoneHitViewport>(View)](const FAssetData& Data)
		{
			const auto Pinned = Weak.Pin();
			const auto* Model = Pinned ? Pinned->GetModel() : nullptr;
			return Model && Model->GetSkeleton()->ShouldFilterAsset(Data);
		})
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)[Label(TEXT("采样时间"))]
		+ SHorizontalBox::Slot().FillWidth(1)[Time.ToSharedRef()]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(STextBlock).Text_Lambda([this] { return Text(*FString::Printf(TEXT(" / %.2fs"), View->GetAnimLength())); })]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f,.6f,.18f))
		.Visibility_Lambda([this]
		{
			return !View->GetPoseMessage().IsEmpty() || (Config.IsValid() && Config->PreviewTime > View->GetAnimLength())
				? EVisibility::Visible : EVisibility::Collapsed;
		})
		.Text_Lambda([this]
		{
			if (!View->GetPoseMessage().IsEmpty()) return FText::FromString(View->GetPoseMessage());
			return Config.IsValid() && Config->PreviewTime > View->GetAnimLength() ? Text(TEXT("超出动画时长，预览末帧")) : FText();
		})
	];
}

TSharedRef<SWidget> SBoneHitPanel::SkeletonPanel()
{
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).Font(FAppStyle::GetFontStyle("NormalFontBold")).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			.Text_Lambda([this] { return View->GetModel() ? FText::FromName(View->GetModel()->GetSkeleton()->GetFName()) : Text(TEXT("无骨架")); })]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState S) { View->bShowBones = S == ECheckBoxState::Checked; View->RefreshViewport(); })
			[SNew(STextBlock).Text(Text(TEXT("显示骨架"))) ]]
	]
	+ SVerticalBox::Slot().FillHeight(1)
	[
		SAssignNew(BoneTree, SBoneHitTree)
		.OnContextMenuOpening(this, &SBoneHitPanel::InheritanceMenu)
		.OnHighlight_Lambda([this](const TArray<FName>& Names) { SelectionMessage.Reset(); View->Highlight(Names); })
		.OnPreview(this, &SBoneHitPanel::PreviewBone)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
		.Text_Lambda([this] { return SelectionMessage.IsEmpty() ? Text(TEXT("双击预览  ·  Ctrl / Shift 多选")) : FText::FromString(SelectionMessage); })
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text_Lambda([this]
		{
			const auto& Names = BoneTree->GetSelected();
			if (Names.IsEmpty()) return Text(TEXT("单击骨骼编辑映射和继承"));
			const FString Summary = Names.Num() == 1 ? Names[0].ToString() : FString::Printf(TEXT("共选 %d 根"), Names.Num());
			return FText::FromString(Summary + TEXT("  →  ") + RegionName(Region).ToString());
		}).ToolTipText_Lambda([this]
		{
			return FText::FromString(FString::JoinBy(BoneTree->GetSelected(), TEXT(", "), [](FName Name) { return Name.ToString(); }));
		})]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[SNew(SButton).ContentPadding(FMargin(0, 2)).Text(Text(TEXT("清空选择")))
			.Visibility_Lambda([this] { return BoneTree->GetSelected().IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.OnClicked_Lambda([this] { BoneTree->ClearSelection(); return FReply::Handled(); })]
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SVerticalBox)
		.Visibility_Lambda([this] { return CanEditInheritance() ? EVisibility::Visible : EVisibility::Collapsed; })
		+ SVerticalBox::Slot().AutoHeight().Padding(4)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
			[SNew(SButton).ContentPadding(FMargin(0, 2)).Text(Text(TEXT("+ 命中骨骼"))).HAlign(HAlign_Center)
				.ToolTipText(Text(TEXT("将选中项加入当前部位的「命中骨骼」，跳过已配置的骨骼。")))
				.IsEnabled_Lambda([this] { return CanAddBone(false); })
				.OnClicked_Lambda([this] { AddSelectedBones(false); return FReply::Handled(); })]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
			[SNew(SButton).ContentPadding(FMargin(0, 2)).Text(Text(TEXT("+ 受影响骨骼"))).HAlign(HAlign_Center)
				.ToolTipText(Text(TEXT("将选中项加入当前部位的「受影响骨骼」，跳过已有条目。新条目使用默认权重和延迟。")))
				.IsEnabled_Lambda([this] { return CanAddBone(true); })
				.OnClicked_Lambda([this] { AddSelectedBones(true); return FReply::Handled(); })]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 2)[InheritanceRow(EChannel::Rotation)]
		+ SVerticalBox::Slot().AutoHeight().Padding(6, 2)[InheritanceRow(EChannel::Position)]
		+ SVerticalBox::Slot().AutoHeight().Padding(5, 2)
		[
			SNew(SHorizontalBox).IsEnabled(this, &SBoneHitPanel::CanEditInheritance)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
			[SNew(SButton).ContentPadding(FMargin(6, 3)).Text(Text(TEXT("完全锁定"))).HAlign(HAlign_Center)
				.ToolTipText(Text(TEXT("阻断选中关节从本部位父级继承的位置和旋转，保留基础动画。可能改变骨长。")))
				.OnClicked_Lambda([this] { SetInheritance(0.f, EChannel::Both); return FReply::Handled(); })]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(1)
			[SNew(SButton).ContentPadding(FMargin(6, 3)).Text(Text(TEXT("恢复全部"))).HAlign(HAlign_Center)
				.ToolTipText(Text(TEXT("清除当前部位对选中骨骼的旋转和位置继承设置")))
				.OnClicked_Lambda([this] { SetInheritance({}, EChannel::Both); return FReply::Handled(); })]
		]
	];
}

void SBoneHitPanel::PreviewBone(FName Name)
{
	if (!PickContact(Name, FVector::ZeroVector))
	{
		SelectionMessage = FString::Printf(TEXT("%s 及其父级未配置命中部位"), *Name.ToString());
		return;
	}
	View->SetContact();
}

bool SBoneHitPanel::CanAddName(FName Name, bool bLink) const
{
	if (!Config.IsValid() || !Config->Regions.IsValidIndex(Region) || !View->GetModel()) return false;
	if (Name.IsNone() || View->GetModel()->GetRefSkeleton().FindBoneIndex(Name) == INDEX_NONE) return false;
	if (bLink) return !Config->Regions[Region].Links.ContainsByPredicate([Name](const auto& Link) { return Link.Bone == Name; });
	return !Config->Regions.ContainsByPredicate([Name](const auto& R) { return R.HitBones.Contains(Name); });
}

bool SBoneHitPanel::CanAddBone(bool bLink) const
{
	return BoneTree->GetSelected().ContainsByPredicate([this, bLink](FName Name) { return CanAddName(Name, bLink); });
}

void SBoneHitPanel::AddSelectedBones(bool bLink)
{
	const auto Pending = BoneTree->GetSelected().FilterByPredicate([this, bLink](FName Name) { return CanAddName(Name, bLink); });
	if (Pending.IsEmpty()) return;
	const FScopedTransaction Transaction(FText::FromString(bLink ? TEXT("添加受影响骨骼") : TEXT("添加命中骨骼")));
	auto* Property = RegionsProperty();
	Config->Modify();
	Config->PreEditChange(Property);
	auto& Target = Config->Regions[Region];
	if (bLink)
	{
		for (FName Name : Pending) Target.Links.AddDefaulted_GetRef().Bone = Name;
	}
	else
	{
		Target.HitBones.Append(Pending);
		Bone = Pending[0];
	}
	const int32 Skipped = BoneTree->GetSelected().Num() - Pending.Num();
	SelectionMessage = FString::Printf(TEXT("已添加 %d 根，跳过 %d 根"), Pending.Num(), Skipped);
	FPropertyChangedEvent Edit(Property, EPropertyChangeType::ArrayAdd);
	Config->PostEditChangeProperty(Edit);
	Details->ForceRefresh();
	ScrollToRegion();
}

bool SBoneHitPanel::CanEditInheritance() const
{
	return Config.IsValid() && Config->Regions.IsValidIndex(Region) && BoneTree && !BoneTree->GetSelected().IsEmpty();
}

TSharedRef<SWidget> SBoneHitPanel::InheritanceRow(EChannel Channel)
{
	const bool bPosition = Channel == EChannel::Position;
	return SNew(SHorizontalBox).IsEnabled(this, &SBoneHitPanel::CanEditInheritance)
		.ToolTipText(Text(bPosition ? TEXT("0 保持基础动画位置，1 跟随父级。补偿可能改变骨长。")
			: TEXT("0 阻断父级受击旋转，1 完全继承。保留自身受击。")))
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 5, 0)
		[Label(bPosition ? TEXT("位置继承") : TEXT("旋转继承"))]
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(SNumericEntryBox<float>).MinValue(0.f).MaxValue(1.f).AllowSpin(false)
			.UndeterminedString(Text(TEXT("多值"))).Value(this, &SBoneHitPanel::SelectedWeight, Channel)
			.OnValueCommitted_Lambda([this, Channel](float Weight, ETextCommit::Type Commit)
			{
				if (Commit != ETextCommit::OnCleared && SelectedWeight(Channel) != Weight) SetInheritance(Weight, Channel);
			})]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 1, 0)
		[SNew(SButton).ContentPadding(FMargin(0, 2)).Text(Text(TEXT("阻断"))).OnClicked_Lambda([this, Channel] { SetInheritance(0.f, Channel); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).ContentPadding(FMargin(0, 2)).Text(Text(TEXT("恢复"))).OnClicked_Lambda([this, Channel] { SetInheritance({}, Channel); return FReply::Handled(); })];
}

TOptional<float> SBoneHitPanel::SelectedWeight(EChannel Channel) const
{
	if (!CanEditInheritance()) return 1.f;
	const auto& Target = Config->Regions[Region];
	const auto& Names = BoneTree->GetSelected();
	const bool bPosition = Channel == EChannel::Position;
	const float First = Target.GetInheritWeight(Names[0], bPosition);
	for (FName Name : Names)
	{
		if (Target.GetInheritWeight(Name, bPosition) != First) return {};
	}
	return First;
}

TSharedPtr<SWidget> SBoneHitPanel::InheritanceMenu()
{
	if (!CanEditInheritance()) return nullptr;
	FMenuBuilder Menu(true, nullptr);
	auto Entry = [&](const TCHAR* Title, TOptional<float> Weight, EChannel Channel)
	{
		Menu.AddMenuEntry(Text(Title), FText(), FSlateIcon(),
			FUIAction(FExecuteAction::CreateSP(this, &SBoneHitPanel::SetInheritance, Weight, Channel)));
	};
	Menu.BeginSection(NAME_None, RegionName(Region));
	Entry(TEXT("完全锁定"), 0.f, EChannel::Both);
	Entry(TEXT("恢复全部"), {}, EChannel::Both);
	Menu.EndSection();
	for (auto Channel : {EChannel::Rotation, EChannel::Position})
	{
		Menu.BeginSection(NAME_None, Text(Channel == EChannel::Position ? TEXT("位置继承") : TEXT("旋转继承")));
		Entry(TEXT("阻断继承"), 0.f, Channel);
		Entry(TEXT("继承 25%"), .25f, Channel);
		Entry(TEXT("继承 50%"), .5f, Channel);
		Entry(TEXT("继承 75%"), .75f, Channel);
		Entry(TEXT("恢复默认继承"), {}, Channel);
		Menu.EndSection();
	}
	return Menu.MakeWidget();
}

void SBoneHitPanel::SetInheritance(TOptional<float> Weight, EChannel Channel)
{
	if (!CanEditInheritance()) return;
	const auto& Names = BoneTree->GetSelected();
	auto& Rules = Config->Regions[Region].InheritanceOverrides;
	auto Updated = Rules;
	const float Value = FMath::Clamp(Weight.Get(1.f), 0.f, 1.f);
	int32 Changed = 0;
	for (FName Name : Names)
	{
		const auto Match = [Name](const auto& Rule) { return Rule.Bone == Name; };
		auto* Rule = Updated.FindByPredicate(Match);
		const float Rotation = Channel == EChannel::Position ? (Rule ? Rule->InheritWeight : 1.f) : Value;
		const float Position = Channel == EChannel::Rotation ? (Rule ? Rule->PositionInheritWeight : 1.f) : Value;
		if (Rotation == 1.f && Position == 1.f)
		{
			if (Updated.RemoveAll(Match) > 0) ++Changed;
			continue;
		}
		if (Rule && Rule->InheritWeight == Rotation && Rule->PositionInheritWeight == Position) continue;
		if (!Rule) Rule = &Updated.AddDefaulted_GetRef();
		Rule->Bone = Name;
		Rule->InheritWeight = Rotation;
		Rule->PositionInheritWeight = Position;
		++Changed;
	}
	if (!Changed) return;
	const FScopedTransaction Transaction(Text(TEXT("设置受击继承")));
	auto* Property = RegionsProperty();
	Config->Modify();
	Config->PreEditChange(Property);
	Rules = MoveTemp(Updated);
	FPropertyChangedEvent Edit(Property, EPropertyChangeType::ValueSet);
	Config->PostEditChangeProperty(Edit);
	Details->ForceRefresh();
	ScrollToRegion();
}

void SBoneHitPanel::UpdateMissingBones()
{
	MissingBones.Reset();
	if (!View->GetModel()) return;
	const auto& Ref = View->GetModel()->GetRefSkeleton();
	TArray<FString> Missing;
	auto Check = [&](FName Name)
	{
		if (Ref.FindBoneIndex(Name) == INDEX_NONE) Missing.AddUnique(Name.ToString());
	};
	for (const auto& R : Config->Regions)
	{
		for (FName Name : R.HitBones) Check(Name);
		for (const auto& Link : R.Links) Check(Link.Bone);
		for (const auto& Rule : R.InheritanceOverrides) Check(Rule.Bone);
	}
	if (!Missing.IsEmpty()) MissingBones = TEXT("模型缺少骨骼   ") + FString::Join(Missing, TEXT(", "));
}

TSharedRef<SWidget> SBoneHitPanel::Transport()
{
	auto Speeds = SNew(SUniformGridPanel).SlotPadding(FMargin(1));
	int32 Column = 0;
	for (float Speed : { .1f, .25f, .5f, 1.f })
	{
		Speeds->AddSlot(Column++, 0)[Choice(*FString::Printf(TEXT("%gx"), Speed),
			[this, Speed] { return View->Rate == Speed; }, [this, Speed] { View->Rate = Speed; })];
	}
	return SNew(SVerticalBox).IsEnabled_Lambda([this] { return View->GetPreview().Duration > 0.; })
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
		[SNew(SButton).ContentPadding(FMargin(3, 2)).ToolTipText(Text(TEXT("从峰值开始时重新播放，暂停后继续（视口内按空格）")))
			.Text_Lambda([this] { return Text(View->IsPlaying() ? TEXT("暂停") : TEXT("播放")); })
			.OnClicked_Lambda([this] { View->TogglePlay(); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
		[SNew(SButton).ContentPadding(FMargin(2, 2)).Text(Text(TEXT("峰值定格")))
			.ToolTipText(Text(TEXT("跟随自身转角最大的骨骼峰值（视口内按 Home）")))
			.ButtonColorAndOpacity_Lambda([this] { return View->IsTracking(NAME_None) ? FLinearColor(.08f,.5f,.7f) : FLinearColor::White; })
			.OnClicked_Lambda([this] { View->HoldPeak(); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0).VAlign(VAlign_Center)
		[SNew(SCheckBox).IsChecked(ECheckBoxState::Checked)
			.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { View->bLoop = State == ECheckBoxState::Checked; })
			[SNew(STextBlock).Text(Text(TEXT("循环")))]]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(10, 0, 0, 0)[Speeds]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(0, 5)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[SNew(SSlider).StepSize(.001f)
			.Value_Lambda([this] { const auto& P = View->GetPreview(); return P.Duration > 0. ? float(P.Position / P.Duration) : 0.f; })
			.OnValueChanged_Lambda([this](float Value) { View->Scrub(View->GetPreview().Duration * Value); })]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
		[SNew(STextBlock).Text_Lambda([this]
		{
			const auto& P = View->GetPreview();
			return Text(*FString::Printf(TEXT("%.1f / %.1f ms"), P.Position * 1000., P.Duration * 1000.));
		})]
	];
}

TSharedRef<SWidget> SBoneHitPanel::ReadingsPanel()
{
	auto Header = SNew(SHorizontalBox);
	Header->AddSlot().FillWidth(2.25f).VAlign(VAlign_Center)[Label(TEXT("骨骼"))];
	for (int32 Column = 0; Column < 5; ++Column)
	{
		Header->AddSlot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)
		[
			SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground())
			.Text_Lambda([this, Column]
			{
				static const TCHAR* Angles[] = { TEXT("自身"), TEXT("继承"), TEXT("补偿"), TEXT("合成"), TEXT("峰值") };
				static const TCHAR* Positions[] = { TEXT("位移"), TEXT("补偿"), TEXT("原骨长"), TEXT("现骨长"), TEXT("变化") };
				return Text(bPositionReadings ? Positions[Column] : Angles[Column]);
			})
		];
	}
	return SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(6, 5)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1)
		[Choice(TEXT("骨骼旋转 °"), [this] { return !bPositionReadings; }, [this] { SetReadingMode(false); })]
		+ SHorizontalBox::Slot().FillWidth(1).Padding(2, 0)
		[Choice(TEXT("关节位置 cm"), [this] { return bPositionReadings; }, [this] { SetReadingMode(true); })]
		+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center)
		[Label(TEXT("点击定格"))]
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
	[
		SNew(STextBlock).ColorAndOpacity(FLinearColor(1.f,.25f,.18f))
		.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		.Visibility_Lambda([this] { return MissingBones.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		.Text_Lambda([this] { return FText::FromString(MissingBones); })
		.ToolTipText_Lambda([this] { return FText::FromString(MissingBones); })
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8, 0)
	[
		SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FLinearColor(1.f,.55f,.15f))
		.Visibility_Lambda([this] { return View->GetPreview().Warning.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
		.Text_Lambda([this] { return FText::FromString(View->GetPreview().Warning); })
	]
	+ SVerticalBox::Slot().AutoHeight()
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(FMargin(8, 5, 20, 5))
		.ToolTipText_Lambda([this]
		{
			return Text(bPositionReadings ? TEXT("相对基础姿势的位移与本级补偿距离。骨长变化为正表示拉长，为负表示缩短。")
				: TEXT("自身为直接受击，继承为保留的父级旋转，补偿为抵消的转角，合成为最终角差。带 * 的橙色峰值表示已限幅。"));
		})
		[Header]
	]
	+ SVerticalBox::Slot().FillHeight(1)
	[
		SNew(SScrollBox).ScrollBarAlwaysVisible(true).ScrollBarThickness(FVector2D(8, 8))
		+ SScrollBox::Slot()[SAssignNew(Rows, SVerticalBox)]
	];
}

void SBoneHitPanel::SetReadingMode(bool bPosition)
{
	// 两种读数共用行与滚动位置，切换时不重新生成命中或改变播放进度。
	bPositionReadings = bPosition;
}

FText SBoneHitPanel::ReadingText(int32 Index, int32 Column) const
{
	const auto& Data = View->GetPreview().Readings;
	if (!Data.IsValidIndex(Index) || Data[Index].bMissing) return Text(TEXT("—"));
	const auto& R = Data[Index];
	const double Values[] = { R.Current, R.Inherited, R.Compensation, R.InheritedPoseAngle, R.Peak };
	const double Distances[] = { R.Displacement, R.CorrectionDistance, R.BaseLength, R.CurrentLength, R.LengthChange };
	const double Value = bPositionReadings ? Distances[Column] : Values[Column];
	if (!bPositionReadings && Column == 4 && R.bLimited) return Text(*FString::Printf(TEXT("%.2f*"), Value));
	if (FMath::Abs(Value) < .005) return Text(TEXT("0.00"));
	return Text(*(bPositionReadings && Column == 4 ? FString::Printf(TEXT("%+.2f"), Value) : FString::Printf(TEXT("%.2f"), Value)));
}

FSlateColor SBoneHitPanel::ReadingColor(int32 Index, int32 Column) const
{
	const auto& Data = View->GetPreview().Readings;
	if (!Data.IsValidIndex(Index)) return FSlateColor::UseForeground();
	const auto& R = Data[Index];
	if (R.bMissing) return FLinearColor(1.f,.32f,.18f);
	if (Column == 4)
	{
		if (!bPositionReadings && R.bLimited) return FLinearColor(1.f,.55f,.15f);
		if (bPositionReadings && FMath::Abs(R.LengthChange) >= .005)
			return R.LengthChange > 0. ? FLinearColor(1.f,.3f,.2f) : FLinearColor(.3f,.65f,1.f);
	}
	if (!bPositionReadings && Column == 3) return FLinearColor(.34f,.82f,.92f);
	return FSlateColor::UseForeground();
}

FText SBoneHitPanel::ReadingTip(int32 Index) const
{
	const auto& Data = View->GetPreview().Readings;
	if (!Data.IsValidIndex(Index)) return FText::GetEmpty();
	const auto& R = Data[Index];
	if (R.bMissing) return Text(*FString::Printf(TEXT("%s  ·  模型缺少此骨骼"), *R.Bone.ToString()));
	const FString Peak = R.Peak > 0. ? FString::Printf(TEXT("自身峰值 %.2f°  ·  %.1f ms"), R.Peak, R.PeakTime * 1000.) : TEXT("无自身峰值");
	return Text(*FString::Printf(TEXT("%s  ·  %s%s\n旋转继承 %g%%  ·  位置继承 %g%%"), *R.Bone.ToString(), *Peak,
		R.bLimited ? TEXT("  ·  已限幅") : TEXT(""), R.InheritWeight * 100.f, R.PositionWeight * 100.f));
}

void SBoneHitPanel::PopulateRows()
{
	// 拖动方向时每帧都会重算读数。按行索引绑定，数量未变时复用所有控件。
	const auto& Data = View->GetPreview().Readings;
	if (Rows->NumSlots() == Data.Num()) return;
	Rows->ClearChildren();
	for (int32 Index = 0; Index < Data.Num(); ++Index)
	{
		auto Line = SNew(SHorizontalBox).ToolTipText(this, &SBoneHitPanel::ReadingTip, Index);
		Line->AddSlot().FillWidth(2.25f).VAlign(VAlign_Center)
		[
			SNew(SButton).ContentPadding(FMargin(4, 2)).HAlign(HAlign_Left)
			.Visibility_Lambda([this, Index]
			{
				const auto& Items = View->GetPreview().Readings;
				return Items.IsValidIndex(Index) && Items[Index].Peak > 0. ? EVisibility::Visible : EVisibility::HitTestInvisible;
			})
			.ButtonColorAndOpacity_Lambda([this, Index]
			{
				const auto& Items = View->GetPreview().Readings;
				if (!Items.IsValidIndex(Index) || Items[Index].Peak <= 0.) return FLinearColor::Transparent;
				return View->IsTracking(Items[Index].Bone) ? FLinearColor(.08f,.5f,.7f) : FLinearColor::White;
			})
			.OnClicked_Lambda([this, Index]
			{
				const auto& Items = View->GetPreview().Readings;
				if (Items.IsValidIndex(Index)) View->HoldPeak(Items[Index].Bone);
				return FReply::Handled();
			})
			[
				SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this, Index]
				{
					const auto& Items = View->GetPreview().Readings;
					return Items.IsValidIndex(Index) ? FText::FromName(Items[Index].Bone) : FText::GetEmpty();
				})
			]
		];
		for (int32 Column = 0; Column < 5; ++Column)
		{
			Line->AddSlot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Font(FAppStyle::GetFontStyle("SmallFont"))
				.Text(this, &SBoneHitPanel::ReadingText, Index, Column)
				.ColorAndOpacity(this, &SBoneHitPanel::ReadingColor, Index, Column)
			];
		}
		Rows->AddSlot().AutoHeight().Padding(8, 2)[Line];
	}
}
