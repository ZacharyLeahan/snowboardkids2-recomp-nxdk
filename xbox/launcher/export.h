#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

namespace sk2::xbox {
std::filesystem::path export_game(const std::filesystem::path& parent, std::span<const char> xbe,
                                  std::span<const uint8_t> rom, std::span<const std::string> mods = {});
}
