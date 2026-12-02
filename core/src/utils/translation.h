#pragma once
#include <string>
#include <vector>
#include <module.h>

// Simple JSON-based UI translation system.
// - trans::tr("Label##id") translates the visible part of a label while
//   preserving the ImGui ID suffix after '##'.
// - trans::trList("A\0B\0") translates every item of a combo/list string.
// - When no translation is available, the original string is returned as-is.
namespace trans {
    // Load '<resDir>/lang/<language>.json' and collect the glyphs used by it
    // so the font atlas can be built accordingly.
    void init(const std::string& resDir, const std::string& language);

    // Translate a single UI string (preserves any '##id' suffix)
    SDRPP_EXPORT const char* tr(const char* str);

    // Translate a '\0' separated item list (combo boxes, radio buttons, ...)
    SDRPP_EXPORT const char* trList(const char* items);

    // Unicode codepoints used by the currently loaded translation (UTF-8)
    SDRPP_EXPORT const std::vector<uint32_t>& getUsedCodepoints();

    // True if a translation table was successfully loaded
    SDRPP_EXPORT bool loaded();
}
