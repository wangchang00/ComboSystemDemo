#include "RuntimeImGuiSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if WITH_RUNTIME_IMGUI
#include "imgui.h"
#include "GameAnimationSample/Camera/FocusComponent.h"
#include "GameAnimationSample/HitSystem/BackForceComponent.h"

static TAutoConsoleVariable<int32> CVarRuntimeImGui(
    TEXT("Debug.ImGui"), 0,
    TEXT("显示运行时调试台，0 隐藏，1 显示。"), ECVF_Default);
#endif

bool URuntimeImGuiSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if WITH_RUNTIME_IMGUI
    const UWorld* World = Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && World && !World->IsNetMode(NM_DedicatedServer);
#else
    return false;
#endif
}

bool URuntimeImGuiSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId URuntimeImGuiSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(URuntimeImGuiSubsystem, STATGROUP_Tickables);
}

void URuntimeImGuiSubsystem::Tick(float DeltaTime)
{
#if WITH_RUNTIME_IMGUI
    if (CVarRuntimeImGui.GetValueOnGameThread() == 0)
    {
        return;
    }

    UWorld* World = GetWorld();
    if (!GEngine || !World || !World->GetGameViewport())
    {
        return;
    }

    // Select this world's context explicitly so multiple PIE clients stay isolated.
    const FWorldContext* WorldContext = GEngine->GetWorldContextFromWorld(World);
    const ImGui::FScopedContext Context(WorldContext ? WorldContext->PIEInstance : INDEX_NONE);
    if (!Context)
    {
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(460.0f, 340.0f), ImGuiCond_FirstUseEver);
    bool bOpen = true;
    if (ImGui::Begin("运行时调试台###Runtime Debugger", &bOpen))
    {
        ImGui::TextUnformatted("游戏运行状态");
        ImGui::Text("世界：%s", TCHAR_TO_UTF8(*World->GetName()));
        ImGui::Text("帧耗时：%.2f 毫秒  |  帧率：%.1f", DeltaTime * 1000.0f,
            DeltaTime > SMALL_NUMBER ? 1.0f / DeltaTime : 0.0f);
        ImGui::Text("运行时间：%.2f 秒", World->GetTimeSeconds());
        ImGui::Separator();

        const APlayerController* Player = World->GetFirstPlayerController();
        const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
        if (Pawn)
        {
            const FVector Location = Pawn->GetActorLocation();
            ImGui::Text("本地角色：%s", TCHAR_TO_UTF8(*Pawn->GetName()));
            ImGui::Text("位置：%.1f, %.1f, %.1f", Location.X, Location.Y, Location.Z);
            ImGui::Text("速度：%.1f 厘米/秒", Pawn->GetVelocity().Size());
            if (const auto* Focus = Pawn->FindComponentByClass<UFocusComponent>())
            {
                const AActor* Target = Focus->GetFocusTarget();
                ImGui::Text("锁定目标：%s", Target ? TCHAR_TO_UTF8(*Target->GetName()) : "未锁定");
            }
            if (const auto* Force = Pawn->FindComponentByClass<UBackForceComponent>())
            {
                ImGui::Text("击退任务：%d", Force->GetActiveTaskCount());
            }
        }
        else
        {
            ImGui::TextUnformatted("暂无本地角色");
        }
        ImGui::Separator();
        ImGui::Checkbox("显示 ImGui 示例窗口", &bShowDemo);
        ImGui::TextWrapped("控制台输入 Debug.ImGui 0 或 1 可隐藏或显示窗口。编辑器运行时按 Shift+F1 释放鼠标。");
    }
    ImGui::End();

    if (!bOpen)
    {
        CVarRuntimeImGui->Set(0, ECVF_SetByConsole);
    }
    else if (bShowDemo)
    {
        ImGui::ShowDemoWindow(&bShowDemo);
    }
#endif
}
