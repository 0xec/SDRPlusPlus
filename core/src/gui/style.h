#pragma once
#include <imgui.h>
#include <string>
#include <module.h>

namespace style {
    SDRPP_EXPORT ImFont* baseFont;
    SDRPP_EXPORT ImFont* bigFont;
    SDRPP_EXPORT ImFont* hugeFont;
    SDRPP_EXPORT float uiScale;
    SDRPP_EXPORT float fontScale;

    bool setDefaultStyle(std::string resDir);
    bool loadFonts(std::string resDir);

    // Queue a UI scale change. The change is applied between frames by
    // backend::beginFrame() -> style::applyPendingScale() so that the font
    // atlas can be rebuilt safely (the current frame may hold font pointers).
    void requestScale(float newUiScale, float newFontScale);
    void applyPendingScale();

    void beginDisabled();
    void endDisabled();
    void testtt();
}

namespace ImGui {
    void LeftLabel(const char* text);
    void FillWidth();
}
