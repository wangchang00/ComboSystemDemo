#include "HitSystemPanel.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameAnimationSample/Character/WcCharacter.h"
#include "HitDebugSubsystem.h"
#include "GameAnimationSample/HitSystem/DamageCalculateComponent.h"
#include "GameAnimationSample/HitSystem/DamageShapeComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#endif

THIRD_PARTY_INCLUDES_START
#include <imgui.h>
THIRD_PARTY_INCLUDES_END

namespace
{
	const char* DirectionLabel(EHitReactionDirection Direction)
	{
		switch (Direction)
		{
		case EHitReactionDirection::Front: return "前";
		case EHitReactionDirection::Back: return "后";
		case EHitReactionDirection::Left: return "左";
		case EHitReactionDirection::Right: return "右";
		default: return "?";
		}
	}

	FString WorldLabel(UWorld* World)
	{
		const TCHAR* Role = World->GetNetMode() == NM_Client ? TEXT("客户端")
			: World->GetNetMode() == NM_Standalone ? TEXT("单机") : TEXT("服务端");
		return FString::Printf(TEXT("%s / %s"), *World->GetName(), Role);
	}

	UWorld* PickHitWorld(UWorld* DefaultWorld)
	{
		static TWeakObjectPtr<UWorld> Selected;
		TArray<UWorld*> Worlds;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && IsValid(Context.World()))
			{
				Worlds.Add(Context.World());
			}
		}
		if (Worlds.IsEmpty())
		{
			return nullptr;
		}
		if (!Worlds.Contains(Selected.Get()))
		{
			Selected = Worlds.Contains(DefaultWorld) ? DefaultWorld : Worlds[0];
			for (UWorld* World : Worlds)
			{
				if (World->GetNetMode() != NM_Client)
				{
					Selected = World;
					break;
				}
			}
		}
		if (ImGui::BeginCombo("调试世界", TCHAR_TO_UTF8(*WorldLabel(Selected.Get()))))
		{
			for (UWorld* World : Worlds)
			{
				ImGui::PushID(World);
				if (ImGui::Selectable(TCHAR_TO_UTF8(*WorldLabel(World)), World == Selected.Get()))
				{
					Selected = World;
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		return Selected.Get();
	}

	void DrawHistory(UHitDebugSubsystem& Debug)
	{
		static char Search[128] = {};
		const auto& History = Debug.GetHistory();
		ImGui::Checkbox("暂停记录", &Debug.bPaused);
		ImGui::SameLine();
		if (ImGui::Button("清空记录"))
		{
			Debug.Clear();
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%d / %d", History.Num(), UHitDebugSubsystem::Capacity);
		ImGui::SetNextItemWidth(-1.f);
		ImGui::InputTextWithHint("##HitFilter", "筛选攻击者、目标、效果 ID 或结果", Search, sizeof(Search));
		if (History.IsEmpty())
		{
			ImGui::TextDisabled("%s", Debug.bPaused ? "记录已暂停。" : "等待命中。记录由服务端的 ProcessHit 产生。");
			return;
		}

		const FString Filter = UTF8_TO_TCHAR(Search);
		const auto Flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable |
			ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX;
		if (!ImGui::BeginTable("Hits", 8, Flags, ImVec2(0.f, ImGui::GetTextLineHeightWithSpacing() * 10.f)))
		{
			return;
		}
		ImGui::TableSetupScrollFreeze(1, 1);
		const float Unit = ImGui::GetFontSize();
		auto Column = [Unit](const char* Title, float Width)
		{
			ImGui::TableSetupColumn(Title, ImGuiTableColumnFlags_WidthFixed, Unit * Width);
		};
		Column("时间", 4.5f);
		Column("攻击者 / 目标", 15.f);
		Column("效果 ID", 7.f);
		Column("冲击 / 方向", 6.f);
		Column("实伤", 4.f);
		Column("结果", 7.f);
		Column("生命变化", 9.f);
		Column("命中骨骼", 8.f);
		ImGui::TableHeadersRow();
		for (int32 I = History.Num() - 1; I >= 0; --I)
		{
			const FHitDebugRecord& Hit = History[I];
			const FString Participants = Hit.Attacker.ToString() + TEXT("\n") + Hit.Target.ToString();
			const FString Effect = Hit.EffectId.IsNone() ? TEXT("内联伤害") : Hit.EffectId.ToString();
			if (!Filter.IsEmpty() && !Participants.Contains(Filter) && !Effect.Contains(Filter) && !Hit.Result.Contains(Filter))
			{
				continue;
			}
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::PushID(I);
			const FString Time = FString::Printf(TEXT("%.2f"), Hit.Time);
			ImGui::Selectable(TCHAR_TO_UTF8(*Time), false, ImGuiSelectableFlags_SpanAllColumns,
				ImVec2(0.f, ImGui::GetTextLineHeight() * 2.f));
			const bool bHovered = ImGui::IsItemHovered();
			ImGui::PopID();
			ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(TCHAR_TO_UTF8(*Participants));
			ImGui::TableSetColumnIndex(2); ImGui::TextUnformatted(TCHAR_TO_UTF8(*Effect));
			ImGui::TableSetColumnIndex(3);
			if (Hit.Direction.IsSet())
			{
				const FText Impact = StaticEnum<EHitImpact>()->GetDisplayNameTextByValue(static_cast<int64>(Hit.Impact));
				ImGui::Text("%s / %s", TCHAR_TO_UTF8(*Impact.ToString()), DirectionLabel(Hit.Direction.GetValue()));
			}
			else
			{
				ImGui::TextDisabled("-");
			}
			ImGui::TableSetColumnIndex(4);
			ImGui::TextColored(Hit.Applied > 0.f ? ImVec4(1.f, 0.63f, 0.35f, 1.f) : ImVec4(0.7f, 0.7f, 0.7f, 1.f), "%.2f", Hit.Applied);
			ImGui::TableSetColumnIndex(5); ImGui::TextUnformatted(TCHAR_TO_UTF8(*Hit.Result));
			ImGui::TableSetColumnIndex(6);
			if (Hit.HealthBefore.IsSet() && Hit.HealthAfter.IsSet())
			{
				ImGui::Text("%.1f -> %.1f", Hit.HealthBefore.GetValue(), Hit.HealthAfter.GetValue());
			}
			else
			{
				ImGui::TextDisabled("-");
			}
			ImGui::TableSetColumnIndex(7); ImGui::TextUnformatted(TCHAR_TO_UTF8(*Hit.Bone.ToString()));
			if (bHovered)
			{
				ImGui::BeginTooltip();
				ImGui::Text("%s -> %s", TCHAR_TO_UTF8(*Hit.Attacker.ToString()), TCHAR_TO_UTF8(*Hit.Target.ToString()));
				ImGui::Text("效果：%s  |  %s", TCHAR_TO_UTF8(*Effect), TCHAR_TO_UTF8(*Hit.Result));
				if (Hit.Direction.IsSet())
				{
					ImGui::Text("基础伤害 %.2f   倍率 %.2f   护甲 %.2f", Hit.Damage, Hit.Multiplier, Hit.Armor);
					ImGui::Text("格挡：%s   实际伤害 %.2f", Hit.bBlocking ? "是" : "否", Hit.Applied);
				}
				ImGui::EndTooltip();
			}
		}
		ImGui::EndTable();
	}

	void DrawTrace(UDamageShapeComponent& Trace)
	{
		ImGui::Checkbox("绘制命中检测", &Trace.bDrawDebug);
		TArray<UHitDebugSubsystem::FWindowInfo> Windows;
		UHitDebugSubsystem::GetWindows(Trace, Windows);
		ImGui::SameLine();
		ImGui::Text("活动窗口 %d  |  检测对象类型 %d", Windows.Num(), Trace.ObjectTypes.Num());
		if (Trace.ObjectTypes.IsEmpty())
		{
			ImGui::TextWrapped("未配置检测对象类型，当前不会执行扫描。");
		}
		for (const auto& Window : Windows)
		{
			const FString Effect = Window.EffectId.IsNone()
				? FString::Printf(TEXT("内联伤害 %.2f"), Window.InlineDamage) : Window.EffectId.ToString();
			ImGui::BulletText("窗口 %d  |  %s  |  有效形状 %d/%d  |  已检测目标 %d", Window.InstanceId,
				TCHAR_TO_UTF8(*Effect), Window.ValidShapes, Window.ShapeCount, Window.Targets);
		}
	}

	void DrawCombatants(UWorld* World)
	{
		const auto* Debug = World->GetSubsystem<UHitDebugSubsystem>();
		int32 Count = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			AActor* Actor = *It;
			auto* Trace = Actor->FindComponentByClass<UDamageShapeComponent>();
			auto* Processor = Actor->FindComponentByClass<UDamageHitProcessComponent>();
			auto* Calculator = Actor->FindComponentByClass<UDamageCalculateComponent>();
			if (!Trace && !Processor && !Calculator)
			{
				continue;
			}
			++Count;
			ImGui::PushID(Actor);
			auto* Character = Cast<AWcCharacter>(Actor);
			FString Label = Actor->GetName();
			if (Character && !Character->MonsterId.IsNone())
			{
				Label += TEXT(" / ") + Character->MonsterId.ToString();
			}
			if (Character && Character->AttributeSet)
			{
				Label += FString::Printf(TEXT("   HP %.1f"), Character->AttributeSet->GetHealth());
			}
			Label += TEXT("###Combatant");
			if (ImGui::CollapsingHeader(TCHAR_TO_UTF8(*Label), ImGuiTreeNodeFlags_DefaultOpen))
			{
				ImGui::BeginDisabled(!Actor->HasAuthority());
				if (Trace)
				{
					DrawTrace(*Trace);
				}
				if (Processor)
				{
					ImGui::Checkbox("无敌", &Processor->bInvulnerable);
					ImGui::SameLine();
					ImGui::Checkbox("格挡", &Processor->bBlocking);
					ImGui::SameLine();
					ImGui::Text("格挡倍率 %.2f  |  可受伤 %s", Processor->BlockMultiplier, Actor->CanBeDamaged() ? "是" : "否");
				}
				if (Calculator)
				{
					ImGui::Text("护甲 %.2f", Calculator->Armor);
				}
				ImGui::EndDisabled();
				if (const FString* Last = Debug && Processor ? Debug->LastReaction(Processor) : nullptr)
				{
					ImGui::TextWrapped("最近受击动画：%s", TCHAR_TO_UTF8(**Last));
				}
				if (Character && Character->GetMesh())
				{
					const auto* Anim = Character->GetMesh()->GetAnimInstance();
					auto* Active = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
					if (Active)
					{
						ImGui::TextWrapped("当前 Montage：%s", TCHAR_TO_UTF8(*Active->GetName()));
					}
				}
			}
			ImGui::PopID();
		}
		if (!Count)
		{
			ImGui::TextDisabled("当前世界没有命中系统组件。");
		}
	}
}

void DrawHitSystemPanel(UWorld* DefaultWorld)
{
	UWorld* World = PickHitWorld(DefaultWorld);
	if (!World)
	{
		ImGui::TextWrapped("请启动 PIE 或模拟运行。此处可查看检测窗口、伤害记录和角色受击状态。");
		return;
	}
	if (World->IsNetMode(NM_Client))
	{
		ImGui::TextWrapped("客户端只显示本地状态。请选择服务端世界查看命中记录和调整开关。");
	}
	else if (auto* Debug = World->GetSubsystem<UHitDebugSubsystem>())
	{
		ImGui::TextDisabled("最近命中（新记录在上，悬停查看结算参数）");
		DrawHistory(*Debug);
	}
	ImGui::Separator();
	DrawCombatants(World);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHitConsolePanelTest, "GameAnimationSample.HitSystem.Console",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHitConsolePanelTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	auto* Debug = World->GetSubsystem<UHitDebugSubsystem>();
	if (!TestNotNull(TEXT("Hit history"), Debug))
	{
		return false;
	}
	if (!TestNotNull(TEXT("Character"), World->SpawnActor<AWcCharacter>()))
	{
		return false;
	}
	for (int32 I = 0; I <= UHitDebugSubsystem::Capacity; ++I)
	{
		FHitDebugRecord Hit;
		Hit.Time = I;
		Hit.Direction = EHitReactionDirection::Front;
		Hit.Result = TEXT("命中");
		Hit.Applied = 10.f;
		Debug->Record(MoveTemp(Hit));
	}
	TestEqual(TEXT("Bounded history"), Debug->GetHistory().Num(), UHitDebugSubsystem::Capacity);
	TestEqual(TEXT("Oldest entry evicted"), Debug->GetHistory()[0].Time, 1.0);

	// Draw offscreen without touching the editor's active ImGui frame.
	ImGuiMemAllocFunc OldAlloc;
	ImGuiMemFreeFunc OldFree;
	void* OldData;
	ImGui::GetAllocatorFunctions(&OldAlloc, &OldFree, &OldData);
	ImGui::SetAllocatorFunctions(
		[](size_t Size, void*)
		{
			return FMemory::Malloc(Size);
		},
		[](void* Ptr, void*)
		{
			FMemory::Free(Ptr);
		});
	ImGuiContext* Previous = ImGui::GetCurrentContext();
	ImGuiContext* Context = ImGui::CreateContext();
	ImGui::SetCurrentContext(Context);
	ON_SCOPE_EXIT
	{
		ImGui::DestroyContext(Context);
		ImGui::SetCurrentContext(Previous);
		ImGui::SetAllocatorFunctions(OldAlloc, OldFree, OldData);
	};
	ImGuiIO& IO = ImGui::GetIO();
	IO.IniFilename = nullptr;
	IO.DisplaySize = ImVec2(1024.f, 768.f);
	IO.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
	ImGui::NewFrame();
	ImGui::SetNextWindowSize(ImVec2(900.f, 640.f));
	ImGui::Begin("HitSystem");
	DrawHistory(*Debug);
	DrawCombatants(World);
	ImGui::End();
	ImGui::Render();
	TestTrue(TEXT("Panel produced draw data"), ImGui::GetDrawData()->TotalVtxCount > 0);
	return true;
}
#endif

