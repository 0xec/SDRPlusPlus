#include <gui/icons.h>
#include <stdint.h>
#include <cstdlib>
#include <config.h>

#define STB_IMAGE_IMPLEMENTATION
#include <imgui/stb_image.h>
#include <imgui/stb_image_resize.h>
#include <filesystem>
#include <utils/flog.h>
#include <gui/style.h>

namespace icons {
    ImTextureID LOGO;
    ImTextureID PLAY;
    ImTextureID STOP;
    ImTextureID MENU;
    ImTextureID MUTED;
    ImTextureID UNMUTED;
    ImTextureID NORMAL_TUNING;
    ImTextureID CENTER_TUNING;

    GLuint loadTexture(std::string path, float scale) {
        int w, h, n;
        stbi_uc* data = stbi_load(path.c_str(), &w, &h, &n, 4);
        if (data == NULL) {
            flog::error("Failed to load texture '{0}'", path);
            return 0;
        }

        // On high-DPI displays, icons are drawn larger than their native size.
        // Render them at a higher resolution so they stay sharp.
        int sw = w;
        int sh = h;
        stbi_uc* finalData = data;
        if (scale > 1.01f && w > 0 && h > 0) {
            sw = (int)((float)w * scale + 0.5f);
            sh = (int)((float)h * scale + 0.5f);
            stbi_uc* scaled = (stbi_uc*)malloc(sw * sh * 4);
            if (scaled != NULL) {
                stbir_resize_uint8(data, w, h, w * 4, scaled, sw, sh, sw * 4, 4);
                stbi_image_free(data);
                finalData = scaled;
            }
        }

        GLuint texId;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sw, sh, 0, GL_RGBA, GL_UNSIGNED_BYTE, (uint8_t*)finalData);
        if (finalData == data) { stbi_image_free(finalData); }
        else { free(finalData); }
        return texId;
    }

    bool load(std::string resDir) {
        if (!std::filesystem::is_directory(resDir)) {
            flog::error("Invalid resource directory: {0}", resDir);
            return false;
        }

        // Supersample icons on high-DPI displays
        float scale = style::uiScale * style::fontScale;
        if (scale < 1.0f) { scale = 1.0f; }

        LOGO = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/sdrpp.png", scale);
        PLAY = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/play.png", scale);
        STOP = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/stop.png", scale);
        MENU = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/menu.png", scale);
        MUTED = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/muted.png", scale);
        UNMUTED = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/unmuted.png", scale);
        NORMAL_TUNING = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/normal_tuning.png", scale);
        CENTER_TUNING = (ImTextureID)(uintptr_t)loadTexture(resDir + "/icons/center_tuning.png", scale);

        return true;
    }
}