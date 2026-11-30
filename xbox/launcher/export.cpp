#include "export.h"

#include <fstream>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

static void write_file(const fs::path& path, std::span<const char> data) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    if (!data.empty()) output.write(data.data(), data.size());
    output.close();
}

fs::path sk2::xbox::export_game(const fs::path& parent, std::span<const char> xbe,
                               std::span<const uint8_t> rom, std::span<const std::string> mods) {
    std::string manifest;
    std::string unsupported;
    bool randomizer = false;
    bool time_trial = false;
    std::string_view executable(xbe.data(), xbe.size());
    for (const auto& mod : mods) {
        randomizer |= mod.starts_with("snowboardkids2_randomizer@");
        time_trial |= mod.starts_with("snowboardkids2_time_trial@");
        std::string marker = "SK2MOD:" + mod;
        marker.push_back('\0');
        if (executable.find(marker) == std::string_view::npos) {
            unsupported += "\n" + mod;
        }
        manifest += mod + "\n";
    }
    if (!unsupported.empty()) {
        throw std::runtime_error("Disable these mods to export with this Xbox executable:" + unsupported);
    }
    if (randomizer && time_trial) {
        throw std::runtime_error("Choose either Randomizer or Time Trial. Both replace the same Story Mode course handler.");
    }
    const fs::path folder = parent / "Snowboard Kids 2";
    if (!fs::create_directory(folder)) {
        throw std::runtime_error("Snowboard Kids 2 already exists here. Choose another destination folder.");
    }
    try {
        write_file(folder / "snowboardkids2.z64", {reinterpret_cast<const char*>(rom.data()), rom.size()});
        write_file(folder / "nv2a.on", {});
        if (!manifest.empty()) write_file(folder / "mods.txt", manifest);
        write_file(folder / "default.xbe", xbe);
    } catch (...) {
        std::error_code ignored;
        for (const char* name : {"default.xbe", "mods.txt", "nv2a.on", "snowboardkids2.z64"}) {
            fs::remove(folder / name, ignored);
        }
        fs::remove(folder, ignored);
        throw std::runtime_error("Could not write the Xbox game. Check free space and folder permissions.");
    }
    return folder;
}
