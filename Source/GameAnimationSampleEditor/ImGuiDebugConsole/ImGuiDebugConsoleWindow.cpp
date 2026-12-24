#include "ImGuiDebugConsoleWindow.h"
#include "FocusFramingDebug.h"
#include "HitSystemPanel.h"

#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameAnimationSample/ComboSystem/ComboSystemComponent.h"
#include "GameAnimationSample/PlayerInput/PlayerInputManagerComp.h"
#include "GameFramework/Actor.h"
#include "ImGuiContext.h"
#include "ImGuiModule.h"

THIRD_PARTY_INCLUDES_START
#include <imgui.h>
THIRD_PARTY_INCLUDES_END

namespace
{
	TSharedPtr<FImGuiContext> DebugConsoleContext;
	FDelegateHandle DebugConsoleDrawHandle;
	bool bDebugConsoleVisible = false;

	const char* GetTriggerEventName(ETriggerEvent Event)
	{
		switch (Event)
		{
		case ETriggerEvent::Started: return "开始";
		case ETriggerEvent::Ongoing: return "进行中";
		case ETriggerEvent::Triggered: return "触发";
		case ETriggerEvent::Canceled: return "取消";
		case ETriggerEvent::Completed: return "完成";
		default: return "无";
		}
	}

	UWorld* GetDebugConsoleWorld()
	{
		UWorld* World = nullptr;
		if (GEditor)
		{
			World = GEditor->PlayWorld.Get();
			if (!World)
			{
				World = GEditor->GetEditorWorldContext().World();
			}
		}

		return World;
	}

	void DrawInputSystemPanel()
	{
		UWorld* World = GetDebugConsoleWorld();
		if (!World)
		{
			ImGui::TextUnformatted("当前没有可用的编辑器或游戏世界。");
			return;
		}

		TArray<UPlayerInputManagerComp*> Components;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (UPlayerInputManagerComp* Component = It->FindComponentByClass<UPlayerInputManagerComp>())
			{
				Components.Add(Component);
			}
		}

		ImGui::Text("世界：%s", TCHAR_TO_UTF8(*World->GetName()));
		ImGui::Text("输入组件数量：%d", Components.Num());
		ImGui::Separator();

		if (Components.IsEmpty())
		{
			ImGui::TextUnformatted("当前世界没有玩家输入管理组件。");
			return;
		}

		for (int32 Index = 0; Index < Components.Num(); ++Index)
		{
			UPlayerInputManagerComp* Component = Components[Index];
			if (!IsValid(Component))
			{
				continue;
			}

			const AActor* Owner = Component->GetOwner();
			const FString Label = FString::Printf(TEXT("%s##InputComponent%d"), Owner ? *Owner->GetName() : TEXT("输入组件"), Index);
			if (!ImGui::CollapsingHeader(TCHAR_TO_UTF8(*Label), ImGuiTreeNodeFlags_DefaultOpen))
			{
				continue;
			}

			if (Component->HasDebugLastInput())
			{
				const FInputActionValue Value = Component->GetDebugLastInputValue();
				ImGui::Text("最近输入：%s / %s%s", TCHAR_TO_UTF8(*Component->GetDebugLastInputTag().ToString()),
					GetTriggerEventName(Component->GetDebugLastInputEvent()),
					Component->WasDebugLastInputBlocked() ? "（已禁用）" : "");
				switch (Value.GetValueType())
				{
				case EInputActionValueType::Boolean:
					ImGui::Text("输入值：%s", Value.Get<bool>() ? "是" : "否");
					break;
				case EInputActionValueType::Axis1D:
					ImGui::Text("输入值：%.3f", Value.Get<float>());
					break;
				case EInputActionValueType::Axis2D:
				{
					const FVector2D Axis = Value.Get<FVector2D>();
					ImGui::Text("输入值：(%.3f，%.3f)", Axis.X, Axis.Y);
					break;
				}
				case EInputActionValueType::Axis3D:
				{
					const FVector Axis = Value.Get<FVector>();
					ImGui::Text("输入值：(%.3f，%.3f，%.3f)", Axis.X, Axis.Y, Axis.Z);
					break;
				}
				default:
					ImGui::TextUnformatted("输入值：不支持的类型");
					break;
				}
			}
			else
			{
				ImGui::TextUnformatted("最近输入：尚未收到输入事件");
			}

			const TArray<FStoredPreInput> CachedInputs = Component->GetStoredPreInputs();
			ImGui::Text("预输入缓存：%d 条", CachedInputs.Num());
			const FString TableId = FString::Printf(TEXT("PreInputTable%d"), Index);
			if (ImGui::BeginTable(TCHAR_TO_UTF8(*TableId), 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
			{
				ImGui::TableSetupColumn("输入标签");
				ImGui::TableSetupColumn("事件");
				ImGui::TableSetupColumn("优先级");
				ImGui::TableSetupColumn("剩余时间（秒）");
				ImGui::TableHeadersRow();
				const float Now = World->GetTimeSeconds();
				for (const FStoredPreInput& Cached : CachedInputs)
				{
					ImGui::TableNextRow();
					ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(TCHAR_TO_UTF8(*Cached.InputTag.ToString()));
					ImGui::TableSetColumnIndex(1); ImGui::TextUnformatted(GetTriggerEventName(Cached.InputEvent));
					ImGui::TableSetColumnIndex(2); ImGui::Text("%d", Cached.Priority);
					ImGui::TableSetColumnIndex(3); ImGui::Text("%.3f", FMath::Max(0.0f, Cached.ExpireTime - Now));
				}
				ImGui::EndTable();
			}

			if (CachedInputs.Num() > 0 && ImGui::Button(TCHAR_TO_UTF8(*FString::Printf(TEXT("清空缓存##%d"), Index))))
			{
				Component->ClearPreInputCache();
			}
		}
	}

	void DrawComboTransitions(const FComboNodeInfoData& Node)
	{
		ImGui::Text("节点 %s 的流转配置（%d）", TCHAR_TO_UTF8(*Node.NodeName.ToString()), Node.Transitions.Num());
		if (Node.Transitions.IsEmpty() || !ImGui::BeginTable("Transitions", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
		{
			return;
		}
		ImGui::TableSetupColumn("触发");
		ImGui::TableSetupColumn("目标节点");
		ImGui::TableSetupColumn("目标技能");
		ImGui::TableSetupColumn("优先级", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableSetupColumn("条件组合", ImGuiTableColumnFlags_WidthFixed);
		ImGui::TableHeadersRow();
		for (const FComboNodeTransition& Edge : Node.Transitions)
		{
			const FString Trigger = Edge.Type == EComboTransitionType::InputTrans ? Edge.InputTag.ToString()
				: (Edge.Type == EComboTransitionType::Auto ? TEXT("自动") : TEXT("无效"));
			const auto TargetNode = Edge.TargetSlotPtr.Pin();
			const FString Ability = TargetNode ? GetNameSafe(TargetNode->StaticData.AbilityClass.Get()) : TEXT("目标缺失");
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0); ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Trigger));
			ImGui::TableSetColumnIndex(1); ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Edge.TargetSlotName.ToString()));
			ImGui::TableSetColumnIndex(2); ImGui::TextWrapped("%s", TCHAR_TO_UTF8(*Ability));
			ImGui::TableSetColumnIndex(3); ImGui::Text("%d", Edge.Priority);
			ImGui::TableSetColumnIndex(4);
			if (Edge.Conditions.IsEmpty())
			{
				ImGui::TextUnformatted("无条件");
			}
			else
			{
				ImGui::Text("%s (%d)", Edge.ConditionMatch == EComboConditionMatch::Any ? "任一" : "全部", Edge.Conditions.Num());
				if (ImGui::IsItemHovered())
				{
					ImGui::BeginTooltip();
					for (auto* Condition : Edge.Conditions)
					{
						ImGui::BulletText("%s", IsValid(Condition) ? TCHAR_TO_UTF8(*Condition->GetConditionDebugDisplayName()) : "缺失条件");
					}
					ImGui::EndTooltip();
				}
			}
		}
		ImGui::EndTable();
	}

	void DrawComboSkillPanel()
	{
		UWorld* World = GetDebugConsoleWorld();
		if (!World)
		{
			ImGui::TextUnformatted("当前没有可用的编辑器或游戏世界。");
			return;
		}
		ImGui::Text("世界：%s", TCHAR_TO_UTF8(*World->GetName()));
		int32 Count = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			for (UComboSystemComponent* Component : TInlineComponentArray<UComboSystemComponent*>(*It))
			{
				if (!IsValid(Component))
				{
					continue;
				}
				++Count;
				const FString Label = FString::Printf(TEXT("%s / %s"), *It->GetName(), *Component->GetName());
				ImGui::PushID(Component);
				if (ImGui::CollapsingHeader(TCHAR_TO_UTF8(*Label), ImGuiTreeNodeFlags_DefaultOpen))
				{
					ImGui::Text("连招资产：%s", TCHAR_TO_UTF8(*GetNameSafe(Component->ComboAsset)));
					const FComboDebugInput& Last = Component->GetDebugLastInput();
					if (Last.Result)
					{
						ImGui::TextWrapped("最近触发：%s | %s -> %s | %s", TCHAR_TO_UTF8(*Last.Tag.ToString()),
							TCHAR_TO_UTF8(*Last.From.ToString()), TCHAR_TO_UTF8(*Last.Target.ToString()), TCHAR_TO_UTF8(Last.Result));
					}
					else
					{
						ImGui::TextUnformatted("尚未收到连招配置中的触发输入");
					}
					const auto& History = Component->GetDebugHistory();
					if (!History.IsEmpty() && ImGui::TreeNode("最近流转记录"))
					{
						for (int32 I = History.Num() - 1; I >= 0; --I)
						{
							const auto& Entry = History[I];
							const auto& Detail = Entry.Detail;
							const char* Trigger = Entry.Trigger == EComboDebugTrigger::Input ? "输入"
								: Entry.Trigger == EComboDebugTrigger::Auto ? "自动"
								: Entry.Trigger == EComboDebugTrigger::Direct ? "直接" : "结束";
							ImGui::TextWrapped("%.2f 秒  %s%s  %s -> %s  %s", Entry.Time, Trigger,
								Entry.bRootFallback ? "（根节点回退）" : "", TCHAR_TO_UTF8(*Detail.From.ToString()),
								TCHAR_TO_UTF8(*Detail.Target.ToString()), Detail.Result ? TCHAR_TO_UTF8(Detail.Result) : "无");
						}
						ImGui::TreePop();
					}
					const auto Current = Component->GetCurrentActiveComboNodePtr();
					const auto* Root = Component->GetDebugRootNode();
					if (Current)
					{
						const auto& Node = Current->StaticData;
						ImGui::Text("当前节点：%s | 技能：%s", TCHAR_TO_UTF8(*Node.NodeName.ToString()), TCHAR_TO_UTF8(*GetNameSafe(Node.AbilityClass.Get())));
						ImGui::Text("连招段数：%d | 节点时间：%.2f 秒", Component->GetComboCount(), Component->GetComboNodeElapsedTime());
						const auto& Tags = Component->GetDebugBlockInputs();
						ImGui::Text("打断窗口：%s", Current.Get() == Root || !Node.bEnableBlockWindow ? "不限制" : (Tags.IsEmpty() ? "关闭" : "开放"));
						for (const FGameplayTag& Tag : Tags)
						{
							ImGui::BulletText("允许打断：%s", TCHAR_TO_UTF8(*Tag.ToString()));
						}
						DrawComboTransitions(Node);
						if (Root && Root != Current.Get() && Node.bAllowRootFallback)
						{
							ImGui::TextUnformatted("输入无匹配时回退到根节点（仅输入流转）");
							ImGui::PushID("Root");
							DrawComboTransitions(Root->StaticData);
							ImGui::PopID();
						}
					}
					else
					{
						ImGui::TextUnformatted(Component->HasBegunPlay() ? "没有当前节点，请检查连招资产和根节点。" : "等待编辑器开始运行");
					}
				}
				ImGui::PopID();
			}
		}
		if (!Count)
		{
			ImGui::TextUnformatted("当前世界没有连招组件。");
		}
	}

	void DrawDebugConsole()
	{
		if (!bDebugConsoleVisible || !DebugConsoleContext.IsValid())
		{
			return;
		}

		// OnBeginFrame is broadcast before ImGui's context BeginFrame delegate, so this
		// callback must explicitly start the frame before submitting widgets.
		DebugConsoleContext->BeginFrame();
		const ImGui::FScopedContext ScopedContext(DebugConsoleContext);
		if (!ScopedContext)
		{
			return;
		}

		bool bOpen = true;
		if (ImGui::Begin("项目调试台", &bOpen))
		{
			if (ImGui::BeginTabBar("DebugConsoleTabs"))
			{
				if (ImGui::BeginTabItem("输入系统"))
				{
					DrawInputSystemPanel();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("连招技能"))
				{
					DrawComboSkillPanel();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("命中系统"))
				{
					DrawHitSystemPanel(GetDebugConsoleWorld());
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem("目标锁定"))
				{
					DrawFocusPanel(GetDebugConsoleWorld());
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
		}
		ImGui::End();

		bDebugConsoleVisible = bOpen;
		if (!bOpen)
		{
			FocusFramingDebug::Clear();
		}
	}
}

void OpenProjectImGuiDebugConsole()
{
	// The editor viewport context is created by the plugin and its overlay is the
	// single host for this debugger. Never create a second Slate window/context.
	DebugConsoleContext = FImGuiModule::Get().FindOrCreateSessionContext(INDEX_NONE);

	if (!DebugConsoleContext.IsValid())
	{
		return;
	}

	if (!DebugConsoleDrawHandle.IsValid())
	{
		DebugConsoleDrawHandle = FCoreDelegates::OnBeginFrame.AddStatic(&DrawDebugConsole);
	}

	bDebugConsoleVisible = true;
}

void CloseProjectImGuiDebugConsole()
{
	FocusFramingDebug::Clear();
	bDebugConsoleVisible = false;
	if (DebugConsoleDrawHandle.IsValid())
	{
		FCoreDelegates::OnBeginFrame.Remove(DebugConsoleDrawHandle);
		DebugConsoleDrawHandle.Reset();
	}
	DebugConsoleContext.Reset();
}
