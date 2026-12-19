#include "RuntimeImGuiSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

#if WITH_RUNTIME_IMGUI
#include "imgui.h"

static TAutoConsoleVariable<int32> CVarRuntimeImGui(
    TEXT("Debug.ImGui"), 0,
    TEXT("Show the runtime debugger: 0 = hidden, 1 = visible."), ECVF_Default);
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

    ImGui::SetNextWindowSize(ImVec2(420.0f, 280.0f), ImGuiCond_FirstUseEver);
    bool bOpen = true;
    if (ImGui::Begin("Runtime Debugger", &bOpen))
    {
        ImGui::TextUnformatted("Game Animation Sample");
        ImGui::Text("World: %s", TCHAR_TO_UTF8(*World->GetName()));
        ImGui::Text("Frame: %.2f ms | FPS: %.1f", DeltaTime * 1000.0f,
            DeltaTime > SMALL_NUMBER ? 1.0f / DeltaTime : 0.0f);
        ImGui::Text("World time: %.2f s", World->GetTimeSeconds());
        ImGui::Separator();

        const APlayerController* Player = World->GetFirstPlayerController();
        const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
        if (Pawn)
        {
            const FVector Location = Pawn->GetActorLocation();
            ImGui::Text("Pawn: %s", TCHAR_TO_UTF8(*Pawn->GetName()));
            ImGui::Text("Position: %.1f, %.1f, %.1f", Location.X, Location.Y, Location.Z);
            ImGui::Text("Speed: %.1f cm/s", Pawn->GetVelocity().Size());
        }
        else
        {
            ImGui::TextUnformatted("No local player pawn");
        }
        ImGui::Separator();
        ImGui::Checkbox("Show ImGui demo", &bShowDemo);
        ImGui::TextWrapped("Console: Debug.ImGui 0/1. In PIE, press Shift+F1 to release the mouse.");
        // Add project-specific runtime debug panels here.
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
