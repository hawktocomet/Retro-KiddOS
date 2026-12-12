// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "ArcadeAspectFitShader.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace KiddosGames {
namespace {

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::string unquote(std::string value) {
    value = trim(std::move(value));
    if (value.size() < 2 || value.front() != '"' || value.back() != '"')
        return value;
    std::string result;
    result.reserve(value.size() - 2);
    for (std::size_t index = 1; index + 1 < value.size(); ++index) {
        if (value[index] == '\\' && index + 2 < value.size()) ++index;
        result.push_back(value[index]);
    }
    return result;
}

std::string quote(std::string_view value) {
    std::string result = "\"";
    for (const char character : value) {
        if (character == '\\' || character == '"') result.push_back('\\');
        result.push_back(character);
    }
    result.push_back('"');
    return result;
}

bool readSinglePassPreset(const std::filesystem::path& path,
                          std::filesystem::path& shader,
                          std::map<std::string, std::string>& properties) {
    std::ifstream input(path);
    if (!input) return false;

    std::string line;
    while (std::getline(input, line)) {
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#') continue;
        const auto equals = line.find('=', first);
        if (equals == std::string::npos) return false;
        const auto key = trim(line.substr(first, equals - first));
        const auto value = unquote(line.substr(equals + 1));
        if (key.empty()) return false;
        properties[key] = value;
    }
    if (!input.eof() || properties.find("shaders") == properties.end() ||
        properties.at("shaders") != "1" ||
        properties.find("shader0") == properties.end())
        return false;

    shader = std::filesystem::path(properties.at("shader0"));
    if (shader.empty()) return false;
    if (shader.is_relative()) shader = path.parent_path() / shader;
    shader = shader.lexically_normal();
    return true;
}

std::string aspectFitShader() {
    return R"GLSL(#if defined(VERTEX)
#if __VERSION__ >= 130
#define COMPAT_VARYING out
#define COMPAT_ATTRIBUTE in
#else
#define COMPAT_VARYING varying
#define COMPAT_ATTRIBUTE attribute
#endif
COMPAT_ATTRIBUTE vec4 VertexCoord;
COMPAT_ATTRIBUTE vec4 TexCoord;
COMPAT_VARYING vec2 TEX0;
uniform mat4 MVPMatrix;
void main() {
    TEX0 = TexCoord.xy;
    gl_Position = MVPMatrix * VertexCoord;
}
#elif defined(FRAGMENT)
#if __VERSION__ >= 130
#define COMPAT_VARYING in
#define COMPAT_TEXTURE texture
out vec4 FragColor;
#else
#define COMPAT_VARYING varying
#define COMPAT_TEXTURE texture2D
#define FragColor gl_FragColor
#endif
#ifdef GL_ES
precision highp float;
#endif
uniform sampler2D Texture;
uniform vec2 OutputSize;
uniform vec2 InputSize;
#ifdef _HAS_ORIGINALASPECT_UNIFORMS
uniform float OriginalAspect;
#endif
COMPAT_VARYING vec2 TEX0;
void main() {
#ifdef _HAS_ORIGINALASPECT_UNIFORMS
    float gameAspect = OriginalAspect;
#else
    float gameAspect = InputSize.x / max(InputSize.y, 1.0);
#endif
    float openingAspect = OutputSize.x / max(OutputSize.y, 1.0);
    vec2 samplePoint = TEX0;
    if (gameAspect > 0.0 && openingAspect > 0.0) {
        if (gameAspect > openingAspect) {
            float contentHeight = openingAspect / gameAspect;
            samplePoint.y = (TEX0.y - 0.5) / contentHeight + 0.5;
            if (samplePoint.y < 0.0 || samplePoint.y > 1.0) {
                FragColor = vec4(0.0, 0.0, 0.0, 1.0);
                return;
            }
        } else {
            float contentWidth = gameAspect / openingAspect;
            samplePoint.x = (TEX0.x - 0.5) / contentWidth + 0.5;
            if (samplePoint.x < 0.0 || samplePoint.x > 1.0) {
                FragColor = vec4(0.0, 0.0, 0.0, 1.0);
                return;
            }
        }
    }
    FragColor = vec4(COMPAT_TEXTURE(Texture, samplePoint).rgb, 1.0);
}
#endif
)GLSL";
}

bool writeAtomically(const std::filesystem::path& path,
                     const std::string& contents) {
    const auto temporary = path.string() + ".part";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return false;
        output.write(contents.data(),
                     static_cast<std::streamsize>(contents.size()));
        output.flush();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return false;
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    return true;
}

} // namespace

bool writeArcadeAspectFitShaderPreset(const std::string& outputDirectory,
                                      const std::string& effectPreset,
                                      std::string& outputPreset) {
    if (outputDirectory.empty()) return false;
    const std::filesystem::path directory(outputDirectory);
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return false;

    std::filesystem::path effectShader;
    std::map<std::string, std::string> effectProperties;
    if (!effectPreset.empty() &&
        !readSinglePassPreset(effectPreset, effectShader,
                              effectProperties))
        return false;

    const auto shaderPath = directory / "arcade-aspect-fit.glsl";
    const auto presetPath = directory / "arcade-aspect-fit.glslp";
    if (!writeAtomically(shaderPath, aspectFitShader())) return false;

    std::ostringstream preset;
    preset << "shaders = " << quote(effectPreset.empty() ? "1" : "2") << '\n'
           << "shader0 = " << quote(shaderPath.string()) << '\n'
           << "scale_type0 = \"viewport\"\n"
           << "filter_linear0 = \"false\"\n"
           << "wrap_mode0 = \"clamp_to_border\"\n"
           << "mipmap_input0 = \"false\"\n"
           << "float_framebuffer0 = \"false\"\n"
           << "srgb_framebuffer0 = \"false\"\n";

    if (!effectPreset.empty()) {
        preset << "shader1 = " << quote(effectShader.string()) << '\n';
        for (const auto& [key, value] : effectProperties) {
            if (key == "shaders" || key == "shader0") continue;
            std::string outputKey;
            if (key.rfind("shader0_", 0) == 0) {
                outputKey = "shader1_" + key.substr(8);
            } else if (!key.empty() && key.back() == '0') {
                outputKey = key.substr(0, key.size() - 1) + "1";
            } else {
                continue;
            }
            preset << outputKey << " = " << quote(value) << '\n';
        }
        if (effectProperties.find("scale_type0") ==
            effectProperties.end())
            preset << "scale_type1 = \"viewport\"\n";
    }

    if (!writeAtomically(presetPath, preset.str())) return false;
    outputPreset = presetPath.string();
    return true;
}

} // namespace KiddosGames
