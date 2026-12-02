#include <gui/style.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <config.h>
#include <utils/flog.h>
#include <filesystem>
#include <utils/translation.h>
#include <imgui/imgui_impl_opengl3.h>

namespace style {
    ImFont* baseFont;
    ImFont* bigFont;
    ImFont* hugeFont;
    ImVector<ImWchar> baseRanges;
    ImVector<ImWchar> bigRanges;
    ImVector<ImWchar> hugeRanges;

#ifndef __ANDROID__
    float uiScale = 1.0f;
#else
    float uiScale = 3.0f;
#endif

    // Framebuffer pixels per UI unit. Used to supersample the font atlas on
    // displays where the framebuffer is bigger than the UI coordinate space
    // (eg. macOS retina, Wayland scaled outputs). 1.0 on Windows and Android.
    float fontScale = 1.0f;

    std::string fontResDir = "";
    bool scaleChangePending = false;
    float pendingUiScale = 1.0f;
    float pendingFontScale = 1.0f;

    bool loadFonts(std::string resDir) {
        ImFontAtlas* fonts = ImGui::GetIO().Fonts;
        fontResDir = resDir;
        if (!std::filesystem::is_directory(resDir)) {
            flog::error("Invalid resource directory: {0}", resDir);
            return false;
        }

        // Clear the atlas so this can be called again to rebuild the fonts (eg. DPI change at runtime)
        fonts->Clear();

        // Create base font range
        ImFontGlyphRangesBuilder baseBuilder;
        baseBuilder.AddRanges(fonts->GetGlyphRangesDefault());
        baseBuilder.AddRanges(fonts->GetGlyphRangesCyrillic());
        baseBuilder.BuildRanges(&baseRanges);

        // Create big font range
        ImFontGlyphRangesBuilder bigBuilder;
        const ImWchar bigRange[] = { '.', '9', 0 };
        bigBuilder.AddRanges(bigRange);
        bigBuilder.BuildRanges(&bigRanges);

        // Create huge font range
        ImFontGlyphRangesBuilder hugeBuilder;
        const ImWchar hugeRange[] = { 'S', 'S', 'D', 'D', 'R', 'R', '+', '+', ' ', ' ', 0 };
        hugeBuilder.AddRanges(hugeRange);
        hugeBuilder.BuildRanges(&hugeRanges);

        // Multiply the font size by the framebuffer scale as well so fonts stay
        // sharp on displays where a framebuffer pixel is bigger than a UI unit
        float fontMul = uiScale * fontScale;

        // Add bigger fonts for frequency select and title
        baseFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 16.0f * fontMul, NULL, baseRanges.Data);
        bigFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 45.0f * fontMul, NULL, bigRanges.Data);
        hugeFont = fonts->AddFontFromFileTTF(((std::string)(resDir + "/fonts/Roboto-Medium.ttf")).c_str(), 128.0f * fontMul, NULL, hugeRanges.Data);

        // Find a font capable of rendering CJK text for the translations.
        // A font placed in <resDir>/fonts/cjk.ttf always has priority.
        static const std::string findCjkFont = [&]() {
            std::string candidates[] = {
                resDir + "/fonts/cjk.ttf",
            #if defined(_WIN32)
                "C:/Windows/Fonts/msyh.ttc",      // Microsoft YaHei
                "C:/Windows/Fonts/msyh.ttf",
                "C:/Windows/Fonts/simhei.ttf",    // SimHei
                "C:/Windows/Fonts/simsun.ttc",   // SimSun
            #elif defined(__APPLE__)
                "/System/Library/Fonts/PingFang.ttc",
                "/System/Library/Fonts/Hiragino Sans GB.ttc",
                "/System/Library/Fonts/STHeiti Light.ttc",
            #else
                "/usr/share/fonts/truetype/wqy/wqy-microhei.ttc",
                "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc",
                "/usr/share/fonts/truetype/arphic/uming.ttc",
            #endif
            };
            for (const std::string& cand : candidates) {
                if (std::filesystem::is_regular_file(cand)) { return cand; }
            }
            return std::string("");
        }();

        if (!findCjkFont.empty()) {
            // Merge the CJK glyphs into the base font so translated text renders
            // correctly while keeping the original font for latin characters
            ImFontGlyphRangesBuilder cjkBuilder;
            cjkBuilder.AddRanges(fonts->GetGlyphRangesChineseSimplifiedCommon());
            cjkBuilder.AddRanges(fonts->GetGlyphRangesDefault());
            for (uint32_t cp : trans::getUsedCodepoints()) { cjkBuilder.AddChar(cp); }
            ImVector<ImWchar> cjkRanges;
            cjkBuilder.BuildRanges(&cjkRanges);

            ImFontConfig cjkConfig;
            cjkConfig.MergeMode = true;
            // By default MergeMode glyphs are merged into the last added font;
            // we want them in the base font that the UI actually draws with
            cjkConfig.DstFont = baseFont;
            if (fonts->AddFontFromFileTTF(findCjkFont.c_str(), 16.0f * fontMul, &cjkConfig, cjkRanges.Data) == NULL) {
                flog::warn("Failed to load CJK font '{0}', translated text may not render!", findCjkFont);
            }
            else {
                flog::info("Loaded CJK font '{0}'", findCjkFont);
            }

            // The CJK glyph set is big, widen the atlas so it doesn't grow too tall
            fonts->TexDesiredWidth = 2048;

            // Verify the merge actually ended up in the UI font (0x4FE1 = 'xin')
            fonts->Build();
            if (baseFont->FindGlyphNoFallback(0x4FE1) != NULL) {
                flog::info("CJK glyph merge into UI font: OK");
            }
            else {
                flog::error("CJK glyph merge into UI font FAILED, translated text will not render!");
            }
        }
        else if (trans::loaded()) {
            flog::warn("No CJK font found, translated text may not render!");
        }

        // Counter-scale so fonts are the same size on screen while keeping the
        // higher resolution glyphs from the atlas
        ImGui::GetIO().FontGlobalScale = 1.0f / fontScale;

        return true;
    }

    void requestScale(float newUiScale, float newFontScale) {
        // Clamp to sane values
        if (newUiScale < 0.5f)   { newUiScale = 0.5f; }
        if (newUiScale > 4.0f)   { newUiScale = 4.0f; }
        if (newFontScale < 0.25f) { newFontScale = 0.25f; }
        if (newFontScale > 4.0f)  { newFontScale = 4.0f; }

        pendingUiScale = newUiScale;
        pendingFontScale = newFontScale;
        scaleChangePending = true;
    }

    void applyPendingScale() {
        if (!scaleChangePending) { return; }
        scaleChangePending = false;
        if (pendingUiScale == uiScale && pendingFontScale == fontScale) { return; }

        float scaleRatio = (uiScale > 0.0f) ? (pendingUiScale / uiScale) : 1.0f;
        uiScale = pendingUiScale;
        fontScale = pendingFontScale;

        // Scale every style property (paddings, spacing, etc...) to the new UI scale
        ImGui::GetStyle().ScaleAllSizes(scaleRatio);

        // Rebuild the fonts with the new scale. The GL texture is only recreated
        // if the renderer already made one, otherwise it is created lazily on the
        // first frame.
        if (!loadFonts(fontResDir)) { return; }
        if (ImGui::GetIO().Fonts->TexID != 0) {
            ImGui_ImplOpenGL3_DestroyFontsTexture();
            ImGui_ImplOpenGL3_CreateFontsTexture();
        }
    }

    void beginDisabled() {
        ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
        auto& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;
        ImVec4 btnCol = colors[ImGuiCol_Button];
        ImVec4 frameCol = colors[ImGuiCol_FrameBg];
        ImVec4 textCol = colors[ImGuiCol_Text];
        btnCol.w = 0.15f;
        frameCol.w = 0.30f;
        textCol.w = 0.65f;
        ImGui::PushStyleColor(ImGuiCol_Button, btnCol);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, frameCol);
        ImGui::PushStyleColor(ImGuiCol_Text, textCol);
    }

    void endDisabled() {
        ImGui::PopItemFlag();
        ImGui::PopStyleColor(3);
    }
}

namespace ImGui {
    void LeftLabel(const char* text) {
        float vpos = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(vpos + GImGui->Style.FramePadding.y);
        ImGui::TextUnformatted(text);
        ImGui::SameLine();
        ImGui::SetCursorPosY(vpos);
    }

    void FillWidth() {
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
    }
}
