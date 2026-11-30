#include "export.h"

#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

static void write_file(const fs::path& path, std::span<const char> data) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    if (!data.empty()) output.write(data.data(), data.size());
    output.close();
}

fs::path sk2::xbox::export_game(const fs::path& parent, std::span<const char> xbe,
                               std::span<const uint8_t> rom) {
    const fs::path folder = parent / "Snowboard Kids 2";
    if (!fs::create_directory(folder)) {
        throw std::runtime_error("Snowboard Kids 2 already exists here. Choose another destination folder.");
    }
    try {
        write_file(folder / "snowboardkids2.z64", {reinterpret_cast<const char*>(rom.data()), rom.size()});
        write_file(folder / "nv2a.on", {});
        write_file(folder / "default.xbe", xbe);
    } catch (...) {
        std::error_code ignored;
        for (const char* name : {"default.xbe", "nv2a.on", "snowboardkids2.z64"}) {
            fs::remove(folder / name, ignored);
        }
        fs::remove(folder, ignored);
        throw std::runtime_error("Could not write the Xbox game. Check free space and folder permissions.");
    }
    return folder;
}
