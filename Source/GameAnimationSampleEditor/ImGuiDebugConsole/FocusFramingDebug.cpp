#include "FocusFramingDebug.h"

#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "GameAnimationSample/Camera/FocusComponent.h"
#include "GameAnimationSample/Camera/WcCameraManager.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

THIRD_PARTY_INCLUDES_START
#include <imgui.h>
THIRD_PARTY_INCLUDES_END

namespace FocusFramingDebug
{
	static TWeakObjectPtr<UFocusComponent> Selected;
	static FDelegateHandle DrawHandle;

	static void DrawProjection(UCanvas& Canvas, const FVector& WorldPoint, const FLinearColor& Color)
	{
		const FVector Point = Canvas.Project(WorldPoint);
		if (Point.Z <= 0. || Point.X < 7 || Point.Y < 7 || Point.X > Canvas.ClipX - 7 || Point.Y > Canvas.ClipY - 7)
		{
			return;
		}
		const FVector2D P(Point.X, Point.Y);
		for (const FVector2D& Arm : { FVector2D(7, 0), FVector2D(0, 7) })
		{
			Canvas.K2_DrawLine(P - Arm, P + Arm, 4.f, FLinearColor::Black);
			Canvas.K2_DrawLine(P - Arm, P + Arm, 2.f, Color);
		}
	}

	static void DrawGuides(UCanvas* Canvas, APlayerController* PC)
	{
		const UFocusComponent* Focus = Selected.Get();
		if (!Focus || !Canvas || !PC || !PC->GetPawn() || PC->GetPawn() != Focus->GetOwner()
			|| PC->GetViewTarget() != PC->GetPawn() || !Canvas->SceneView)
		{
			return;
		}

		// 游戏调试画布已经按本地玩家视口平移和裁切，不能使用编辑器 ImGui 窗口尺寸。
		const auto& Config = Focus->FocusCameraConfig.Framing;

		const FFocusFramingGuides Guides(Config);
		const double W = Canvas->ClipX, H = Canvas->ClipY;
		const double P = W * Guides.PlayerX(), T = W * Guides.TargetX(), M = W * Guides.CenterX();
		const double Y = H * Guides.TargetY;
		const FLinearColor Cyan(0.02f, 0.85f, 1.f);
		const FLinearColor Gold(1.f, 0.6f, 0.04f);
		const FLinearColor White(1.f, 1.f, 1.f, 0.65f);
		// 画出实际参与求解的虚拟目标与世界空间圆柱。固定的金色线仍表示理想投影。
		const auto* Manager = Cast<AWcCameraManager>(PC->PlayerCameraManager);
		const auto* Modify = Manager ? Manager->GetFocusCameraModify() : nullptr;
		if (const auto* Virtual = Modify ? Modify->GetVirtualTarget() : nullptr)
		{
			const FVector Center = Virtual->Location + FVector(0., 0., Config.TargetHeight);
			auto DrawZone = [&](const FVector2D& Extent, const FLinearColor& Color)
			{
				for (int32 I = 0; I < 32; ++I)
				{
					auto Project = [&](int32 Index, double Z)
					{
						const double Angle = UE_TWO_PI * Index / 32.;
						return Canvas->Project(Center + FVector(Extent.X * FMath::Cos(Angle), Extent.X * FMath::Sin(Angle), Z));
					};
					auto Line = [&](const FVector& A, const FVector& B)
					{
						if (A.Z > 0. && B.Z > 0.) Canvas->K2_DrawLine(FVector2D(A), FVector2D(B), 1.5f, Color);
					};
					const FVector Top = Project(I, Extent.Y), Bottom = Project(I, -Extent.Y);
					Line(Top, Project(I + 1, Extent.Y));
					Line(Bottom, Project(I + 1, -Extent.Y));
					if (I % 8 == 0) Line(Top, Bottom);
				}
			};
			if (!Modify->IsSwitchingTarget())
			{
				DrawZone(Virtual->SoftExtent, FLinearColor(1.f, 0.22f, 0.04f));
				DrawZone(Virtual->DeadExtent, FLinearColor(0.08f, 1.f, 0.35f));
			}
			DrawProjection(*Canvas, Center, FLinearColor::White);
		}
		Canvas->K2_DrawLine({P, 0}, {P, H}, 1.f, Cyan);
		Canvas->K2_DrawLine({T, 0}, {T, H}, 1.f, Gold);
		Canvas->K2_DrawLine({0, Y}, {W, Y}, 1.f, Gold);
		Canvas->K2_DrawBox({T - 9, Y - 9}, {18, 18}, 2.f, Gold);
		for (double Top = 0.; Top < H; Top += 18.)
		{
			Canvas->K2_DrawLine({M, Top}, {M, FMath::Min(Top + 8., H)}, 1.f, White);
		}

		// 使用与 SolveFraming 相同的角色原点和目标高度修正，避开动画骨骼与 UI 挂点。
		DrawProjection(*Canvas, Focus->GetOwner()->GetActorLocation(), Cyan);
		if (const AActor* Target = Focus->GetFocusTarget(); IsValid(Target))
		{
			DrawProjection(*Canvas, Target->GetActorLocation() + FVector(0, 0, Config.TargetHeight), Gold);
		}
	}

	void Clear()
	{
		if (DrawHandle.IsValid())
		{
			UDebugDrawService::Unregister(DrawHandle);
			DrawHandle.Reset();
		}
		Selected.Reset();
	}

	static bool DrawPercent(const char* Label, float& Ratio, float Min, float Max)
	{
		float Percent = Ratio * 100.f;
		if (!ImGui::SliderFloat(Label, &Percent, Min, Max, "%.2f%%", ImGuiSliderFlags_AlwaysClamp))
		{
			return false;
		}
		Ratio = Percent / 100.f;
		return true;
	}

	static bool DrawSettings(FFocusCameraConfig& Settings)
	{
		auto& Framing = Settings.Framing;
		bool bChanged = ImGui::Checkbox("锁定相机", &Settings.bEnabled);
		ImGui::SameLine();
		bChanged |= ImGui::Checkbox("动态构图", &Framing.bEnabled);
		ImGui::SameLine();
		bChanged |= ImGui::Checkbox("主角在右", &Framing.bMirror);

		ImGui::PushItemWidth(-7.5f * ImGui::GetFontSize());
		bChanged |= DrawPercent("横向中点", Framing.CenterX, 25.f, 75.f);
		bChanged |= DrawPercent("横向间隔", Framing.Separation, 1.f, 50.f);
		bChanged |= DrawPercent("目标纵向位置", Framing.TargetY, 10.f, 90.f);
		constexpr auto Clamp = ImGuiSliderFlags_AlwaysClamp;
		constexpr float Max = TNumericLimits<float>::Max();
		if (ImGui::TreeNode("镜头过渡"))
		{
			bChanged |= ImGui::DragFloat("锁定过渡时长", &Settings.LockDuration, 0.01f, 0.f, Max, "%.2f s", Clamp);
			ImGui::SetItemTooltip("0 秒立即对准。非零时受最大水平转速限制。锁定过渡曲线在主角的锁定相机配置 → 镜头过渡中编辑。");
			bChanged |= ImGui::DragFloat("切锁过渡时长", &Settings.SwitchDuration, 0.01f, 0.f, Max, "%.2f s", Clamp);
			ImGui::SetItemTooltip("0 秒直接切换虚拟目标。切锁过渡曲线在主角的锁定相机配置 → 镜头过渡中编辑。");
			bChanged |= ImGui::DragFloat("解锁过渡时长", &Settings.UnlockDuration, 0.01f, 0.f, Max, "%.2f s", Clamp);
			ImGui::SetItemTooltip("0 秒立即恢复自由镜头。解锁过渡曲线在主角的锁定相机配置 → 镜头过渡中编辑。");
			ImGui::TreePop();
		}
		bChanged |= ImGui::DragFloat("构图臂长", &Framing.ArmLength, 1.f, 100.f, Max, "%.1f cm", Clamp);
		bChanged |= ImGui::DragFloat("目标高度修正", &Framing.TargetHeight, 0.5f, 0.f, 0.f, "%.1f cm");
		bChanged |= ImGui::SliderFloat("最大绕转角", &Framing.MaxOrbit, 0.f, 80.f, "%.1f°", Clamp);
		bChanged |= ImGui::SliderFloat("构图最大俯角", &Framing.MaxDownAngle, 0.f, 80.f, "%.1f°", Clamp);
		bChanged |= ImGui::SliderFloat("构图最大仰角", &Framing.MaxUpAngle, 0.f, 80.f, "%.1f°", Clamp);

		if (ImGui::TreeNodeEx("死区与弹簧跟随", ImGuiTreeNodeFlags_DefaultOpen))
		{
			auto& Follow = Settings.Follow;
			bChanged |= ImGui::Checkbox("构图死区", &Follow.bUseDeadZone);
			ImGui::SameLine();
			bChanged |= ImGui::Checkbox("弹簧阻尼", &Follow.bUseSpring);
			ImGui::BeginDisabled(!Follow.bUseDeadZone);
			ImGui::TextColored(ImVec4(0.32f, 1.f, 0.6f, 1.f), "白色十字为虚拟目标，绿色圆柱内只衰减目标惯性");
			bChanged |= DrawPercent("水平死区半宽", Follow.DeadX, 0.f, 50.f);
			bChanged |= DrawPercent("垂直死区半高", Follow.DeadY, 0.f, 50.f);
			ImGui::TextColored(ImVec4(1.f, 0.55f, 0.26f, 1.f), "橙色圆柱限制目标滞后，贴身时水平半径自动收窄");
			bChanged |= DrawPercent("水平软区半宽", Follow.SoftX, 0.f, 50.f);
			bChanged |= DrawPercent("垂直软区半高", Follow.SoftY, 0.f, 50.f);
			if (Follow.SoftX < Follow.DeadX || Follow.SoftY < Follow.DeadY)
			{
				ImGui::TextWrapped("软区小于死区的轴越界后直接以全速为目标。");
			}
			bChanged |= ImGui::SliderFloat("软区响应过渡速度", &Follow.SoftTransitionSpeed, 0.f, 60.f, "%.1f", Clamp);
			bChanged |= ImGui::SliderFloat("死区惯性衰减速度", &Follow.DeadZoneDecaySpeed, 0.f, 60.f, "%.1f", Clamp);
			ImGui::TextWrapped("过渡为 0 时直接切换强度，衰减为 0 时虚拟目标立即停止，镜头仍完成构图。");
			bChanged |= ImGui::DragFloat("主角水平死区", &Follow.PlayerRadius, 0.25f, 0.f, Max, "%.1f cm", Clamp);
			bChanged |= ImGui::DragFloat("主角垂直死区", &Follow.PlayerHalfHeight, 0.25f, 0.f, Max, "%.1f cm", Clamp);
			ImGui::EndDisabled();
			ImGui::BeginDisabled(!Follow.bUseSpring);
			bChanged |= ImGui::SliderFloat("水平弹簧频率", &Follow.YawHz, 0.1f, 20.f, "%.2f Hz", Clamp);
			bChanged |= ImGui::SliderFloat("垂直弹簧频率", &Follow.PitchHz, 0.1f, 20.f, "%.2f Hz", Clamp);
			bChanged |= ImGui::SliderFloat("位置弹簧频率", &Follow.PositionHz, 0.1f, 20.f, "%.2f Hz", Clamp);
			bChanged |= ImGui::SliderFloat("弹簧阻尼比", &Follow.DampingRatio, 0.1f, 3.f, "%.2f", Clamp);
			ImGui::TextWrapped("阻尼比 1 为临界阻尼，低于 1 可能回弹。关闭弹簧后使用原跟随速度。");
			ImGui::EndDisabled();
			ImGui::TreePop();
		}

		if (ImGui::TreeNode("跟随、穿身与碰撞"))
		{
			bChanged |= ImGui::DragFloat("水平跟随速度", &Settings.YawSpeed, 0.05f, 0.f, Max, "%.2f", Clamp);
			bChanged |= ImGui::DragFloat("垂直跟随速度", &Settings.PitchSpeed, 0.05f, 0.f, Max, "%.2f", Clamp);
			bChanged |= ImGui::DragFloat("构图过渡速度", &Framing.BlendSpeed, 0.05f, 0.f, Max, "%.2f", Clamp);
			bChanged |= ImGui::DragFloat("最大水平转速", &Framing.MaxYawRate, 1.f, 0.f, Max, "%.1f°/s", Clamp);
			bChanged |= ImGui::DragFloat("穿身保持距离", &Settings.MinDistance, 0.5f, 0.f, Max, "%.1f cm", Clamp);
			bChanged |= ImGui::DragFloat("穿身恢复距离", &Framing.ResumeDistance, 0.5f, 0.f, Max, "%.1f cm", Clamp);
			bChanged |= ImGui::DragFloat("构图碰撞半径", &Framing.ProbeRadius, 0.1f, 0.f, Max, "%.1f cm", Clamp);
			ImGui::TextWrapped("最大转速为 0 时不限速，碰撞半径为 0 时沿用弹簧臂设置。");
			ImGui::TreePop();
		}
		if (ImGui::TreeNode("基础控制旋转"))
		{
			bChanged |= ImGui::SliderFloat("基础俯视角度", &Settings.DownAngle, 0.f, 89.f, "%.1f°", Clamp);
			bChanged |= ImGui::SliderFloat("控制最大俯角", &Settings.MaxDownAngle, 0.f, 89.f, "%.1f°", Clamp);
			bChanged |= ImGui::SliderFloat("控制最大仰角", &Settings.MaxUpAngle, 0.f, 89.f, "%.1f°", Clamp);
			ImGui::TextWrapped("动态构图开启时，画面俯仰由目标纵向位置和构图角度限制决定。");
			ImGui::TreePop();
		}
		ImGui::PopItemWidth();
		return bChanged;
	}

	static void DrawTuning(UFocusComponent& Focus)
	{
		if (!ImGui::TreeNodeEx("锁定构图参数", ImGuiTreeNodeFlags_DefaultOpen))
		{
			return;
		}

		// 首次拖动前保存该 PIE 实例的状态。切换绘制、关闭窗口或切换玩家不会覆盖快照。
		static TMap<TWeakObjectPtr<UFocusComponent>, FFocusCameraConfig> Originals;
		const TWeakObjectPtr<UFocusComponent> Key(&Focus);
		auto& Settings = Focus.FocusCameraConfig;
		ImGui::BeginDisabled(!Originals.Contains(Key));
		if (ImGui::Button("还原本次调整"))
		{
			Originals.RemoveAndCopyValue(Key, Settings);
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (ImGui::Button("复制相机配置"))
		{
			FString Text;
			FFocusCameraConfig::StaticStruct()->ExportText(Text, &Settings, nullptr, &Focus, PPF_Copy, nullptr);
			ImGui::SetClipboardText(TCHAR_TO_UTF8(*Text));
		}
		ImGui::SetItemTooltip("复制完整的锁定相机配置，可粘贴到蓝图的同名属性。");
		ImGui::TextDisabled("仅本次运行生效。Ctrl + 点击可精确输入。");
		const FFocusCameraConfig Before = Settings;
		if (DrawSettings(Settings) && !Originals.Contains(Key))
		{
			for (auto It = Originals.CreateIterator(); It; ++It)
			{
				if (!It.Key().IsValid()) It.RemoveCurrent();
			}
			Originals.Add(Key, Before);
		}
		ImGui::TreePop();
	}

	void DrawControls(UFocusComponent& Focus)
	{
		const APawn* Pawn = Cast<APawn>(Focus.GetOwner());
		const auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
		const bool bLocal = PC && PC->GetLocalPlayer();
		const bool bActive = Selected.Get() == &Focus;
		ImGui::BeginDisabled(!bLocal && !bActive);
		if (ImGui::Button(bActive ? "关闭构图绘制###Framing" : "绘制锁定构图###Framing"))
		{
			Clear();
			if (!bActive)
			{
				Selected = &Focus;
				DrawHandle = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateStatic(&DrawGuides));
			}
		}
		ImGui::EndDisabled();
		if (bLocal)
		{
			DrawTuning(Focus);
		}
		if (Selected.Get() == &Focus)
		{
			const auto& Settings = Focus.FocusCameraConfig;
			const FFocusFramingGuides Guides(Settings.Framing);
			ImGui::TextColored(ImVec4(0.2f, 0.9f, 1.f, 1.f), "主角 X %.2f%%", Guides.PlayerX() * 100.);
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(1.f, 0.8f, 0.2f, 1.f), "目标 X %.2f%%   Y %.2f%%", Guides.TargetX() * 100., Guides.TargetY * 100.);
			ImGui::Text("中点 %.2f%%   间隔 %.2f%%", Guides.CenterX() * 100., Guides.Gap * 100.);
			ImGui::TextWrapped("实线为构图基准，白色虚线为中点，十字为实际投影。");
			if (!Settings.bEnabled || !Settings.Framing.bEnabled)
			{
				ImGui::TextDisabled("动态构图未启用，仅预览基准。");
			}
		}
	}
}
