// SPDX-License-Identifier: GPL-3.0-or-later
#include "../services/ArcadeAspectFitShader.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

std::string read(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input),
            std::istreambuf_iterator<char>()};
}

void write(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << content;
    assert(output.good());
}

} // namespace

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::filesystem::path root(argv[1]);
    const auto effects = root / "effects with spaces";
    const auto effectShader = effects / "scanline.glsl";
    const auto effectPreset = effects / "scanline.glslp";
    write(effectShader, "// selected effect source\n");
    write(effectPreset,
        "shaders = \"1\"\n"
        "shader0 = \"scanline.glsl\"\n"
        "filter_linear0 = \"false\"\n"
        "scale_type0 = \"viewport\"\n"
        "alias0 = \"\"\n"
        "shader0_GRID_STRENGTH = \"0.65\"\n");

    std::string presetPath;
    assert(KiddosGames::writeArcadeAspectFitShaderPreset(
        (root / "chain").string(), effectPreset.string(), presetPath));
    const auto preset = read(presetPath);
    const auto shader = read(root / "chain/arcade-aspect-fit.glsl");
    assert(preset.find("shaders = \"2\"") != std::string::npos);
    assert(preset.find("scale_type0 = \"viewport\"") !=
           std::string::npos);
    assert(preset.find("shader1 = \"" + effectShader.string() + "\"") !=
           std::string::npos);
    assert(preset.find("filter_linear1 = \"false\"") !=
           std::string::npos);
    assert(preset.find("scale_type1 = \"viewport\"") !=
           std::string::npos);
    assert(preset.find("alias1 = \"\"") != std::string::npos);
    assert(preset.find("shader1_GRID_STRENGTH = \"0.65\"") !=
           std::string::npos);
    assert(shader.find("OriginalAspect") != std::string::npos);
    assert(shader.find("OutputSize.x / max(OutputSize.y, 1.0)") !=
           std::string::npos);
    assert(shader.find("FragColor = vec4(0.0, 0.0, 0.0, 1.0)") !=
           std::string::npos);
    assert(shader.find("samplePoint.x = (TEX0.x - 0.5) / contentWidth") !=
           std::string::npos);
    assert(shader.find("samplePoint.y = (TEX0.y - 0.5) / contentHeight") !=
           std::string::npos);

    std::string cleanPresetPath;
    assert(KiddosGames::writeArcadeAspectFitShaderPreset(
        (root / "clean-chain").string(), {}, cleanPresetPath));
    const auto cleanPreset = read(cleanPresetPath);
    assert(cleanPreset.find("shaders = \"1\"") != std::string::npos);
    assert(cleanPreset.find("shader1") == std::string::npos);

    const auto unsupportedPreset = root / "multi-pass.glslp";
    write(unsupportedPreset,
        "shaders = \"2\"\nshader0 = \"a.glsl\"\n");
    std::string unused;
    assert(!KiddosGames::writeArcadeAspectFitShaderPreset(
        (root / "invalid-chain").string(), unsupportedPreset.string(),
        unused));
    assert(unused.empty());
}
