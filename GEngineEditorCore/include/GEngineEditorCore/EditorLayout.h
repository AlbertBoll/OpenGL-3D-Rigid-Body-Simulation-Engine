#pragma once
#include <imgui/imgui.h>

namespace GEngine::EditorCore
{
    inline constexpr int CurrentLayoutVersion=4;
    bool IsRecognizedLegacyDefault(ImGuiID dock);
    // Returns true when the saved legacy default was migrated.
    bool PrepareLayout(bool& prepared, bool& reset, int& version);
    bool PrepareLayout(bool& prepared, bool& reset, int& version,bool projectTools);
}
