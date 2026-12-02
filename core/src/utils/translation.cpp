#include <utils/translation.h>
#include <utils/flog.h>
#include <json.hpp>
#include <filesystem>
#include <fstream>
#include <map>

namespace trans {
    std::map<std::string, std::string> translations;
    std::map<std::string, std::string> cache;   // Original -> translated (stable storage)
    std::vector<uint32_t> usedCodepoints;
    bool isLoaded = false;

    static void collectCodepoints(const std::string& str) {
        size_t i = 0;
        while (i < str.size()) {
            unsigned char c = (unsigned char)str[i];
            uint32_t cp = 0;
            int len = 0;
            if (c < 0x80) { i++; continue; }
            else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
            else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
            else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
            else { i++; continue; }

            bool valid = true;
            for (int j = 1; j < len; j++) {
                if (i + j >= str.size() || ((unsigned char)str[i + j] & 0xC0) != 0x80) { valid = false; break; }
                cp = (cp << 6) | ((unsigned char)str[i + j] & 0x3F);
            }
            if (!valid) { i++; continue; }
            usedCodepoints.push_back(cp);
            i += len;
        }
    }

    void init(const std::string& resDir, const std::string& language) {
        isLoaded = false;
        translations.clear();
        cache.clear();
        usedCodepoints.clear();

        if (language.empty() || language == "en") { return; }

        std::string path = resDir + "/lang/" + language + ".json";
        if (!std::filesystem::is_regular_file(path)) {
            flog::warn("Translation file '{0}' does not exist, falling back to English", path);
            return;
        }

        try {
            std::ifstream file(path.c_str());
            nlohmann::json data;
            file >> data;
            file.close();

            if (!data.is_object()) {
                flog::error("Translation file '{0}' is not a JSON object", path);
                return;
            }

            for (auto const& [_key, _value] : data.items()) {
                if (!_value.is_string()) { continue; }
                translations[_key] = _value.get<std::string>();
                collectCodepoints(_value.get<std::string>());
            }
        }
        catch (std::exception& e) {
            flog::error("Failed to load translation file '{0}': {1}", path, e.what());
            return;
        }

        isLoaded = true;
        flog::info("Loaded UI translation '{0}' ({1} strings)", language, translations.size());
    }

    const char* tr(const char* str) {
        if (!isLoaded || !str) { return str; }

        // Already translated once, use the cached (stable) copy
        auto cit = cache.find(str);
        if (cit != cache.end()) { return cit->second.c_str(); }

        // Split off the ImGui ID suffix so it is never translated
        std::string key = str;
        size_t idPos = key.find("##");
        std::string display = (idPos == std::string::npos) ? key : key.substr(0, idPos);
        std::string suffix = (idPos == std::string::npos) ? "" : key.substr(idPos);

        auto tit = translations.find(display);
        if (tit == translations.end()) { return str; }

        std::string translated = tit->second + suffix;
        auto [it, ok] = cache.emplace(key, std::move(translated));
        return it->second.c_str();
    }

    const char* trList(const char* items) {
        if (!isLoaded || !items) { return items; }

        // The key must cover the whole NUL-separated list, so it can not be
        // built with the std::string(const char*) constructor (that one stops
        // at the first NUL). Walk the segments like ImGui's combo does.
        std::string key;
        const char* p = items;
        while (*p) {
            size_t len = strlen(p);
            key.append(p, len + 1);
            p += len + 1;
        }
        key += '\0';

        auto cit = cache.find(key);
        if (cit != cache.end()) { return cit->second.c_str(); }

        std::string out;
        out.reserve(key.size() + 32);
        p = items;
        while (*p) {
            size_t len = strlen(p);
            std::string seg(p, len);
            auto tit = translations.find(seg);
            if (tit != translations.end()) { seg = tit->second; }
            out += seg;
            out += '\0';
            p += len + 1;
        }
        out += '\0';

        auto [it, ok] = cache.emplace(std::move(key), std::move(out));
        return it->second.c_str();
    }

    const std::vector<uint32_t>& getUsedCodepoints() {
        return usedCodepoints;
    }

    bool loaded() {
        return isLoaded;
    }
}
