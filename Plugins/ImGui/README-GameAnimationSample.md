# GameAnimationSample runtime ImGui integration

This directory is a copy of the supplied Desktop/ImGui-Main plugin (VesCodes ImGui 1.3).
The original LICENSE is retained. The project enables the ImGui runtime module.

## Use

1. Restart the Unreal Editor after building native code.
2. Start PIE or a Development standalone game.
3. Open the Unreal console and enter: Debug.ImGui 1
4. In PIE, Shift+F1 releases the mouse to interact with the debugger.
5. Debug.ImGui 0 (or the window close button) hides it.

The panel shows frame time, FPS, world time, pawn name, position and speed.
Enable Show ImGui demo to explore widgets. No actor placement or Blueprint setup is required.
The console variable applies to all PIE worlds; each world draws into its own ImGui context.

## Extend

Source/GameAnimationSample/Debug/RuntimeImGuiSubsystem.cpp is the entry point.
Draw project-specific panels in Tick after the valid FScopedContext check.
Other C++ modules using imgui.h must add ImGui to their Build.cs dependencies.
Use ImGui::FScopedContext and check it before drawing each frame.
Game debug UI is compiled out in Shipping and Server targets via WITH_RUNTIME_IMGUI.
The supplied vendor plugin remains enabled as a Runtime plugin.

## UE 5.4 compatibility

ImGuiContext.cpp uses TConstArrayView64<uint8> for CreateTransient image data because
MakeConstArrayView is unavailable in UE 5.4. No changes were made to the Desktop original.
