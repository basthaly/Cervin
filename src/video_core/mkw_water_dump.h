// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <system_error>

#include "common/common_types.h"
#include "common/fs/fs_paths.h"
#include "common/fs/path_util.h"
#include "common/logging.h"

namespace VideoCommon {

/// Mario Kart World's water surface collision height map, for the Survival airship hunt (owner
/// 2026-12-05: Lakitu keeps taking the player, and the computer racers too, on the airships;
/// nothing on the emulator's side changed it so far). CERVIN_MKW_WATER_DUMP=1: every 2 s the map
/// (256x256, four signed 16-bit channels, rows of 2048 bytes) is written to
/// <log>/mkw_water/water-NNN.bin (a ring of 300) and its channels' range goes to the log.
inline void MaybeDumpMkwWaterMap(std::span<const u8> data) {
    static const bool enabled = [] {
        const char* const value = std::getenv("CERVIN_MKW_WATER_DUMP");
        return value != nullptr && value[0] == '1';
    }();
    if (!enabled || data.size() < 256 * 2048) {
        return;
    }
    static auto last = std::chrono::steady_clock::time_point{};
    static u32 index = 0;
    const auto now = std::chrono::steady_clock::now();
    if (last != std::chrono::steady_clock::time_point{} && now - last < std::chrono::seconds{2}) {
        return;
    }
    last = now;
    const auto folder =
        Common::FS::GetEdenPath(Common::FS::EdenPath::LogDir) / "mkw_water";
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    char name[32];
    std::snprintf(name, sizeof(name), "water-%03u.bin", index % 300);
    {
        std::ofstream file(folder / name, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(data.data()), 256 * 2048);
    }
    // Per channel: lowest, highest, mean and how many texels sit at either end of the range.
    std::array<s32, 4> low{32767, 32767, 32767, 32767};
    std::array<s32, 4> high{-32768, -32768, -32768, -32768};
    std::array<s64, 4> sum{};
    std::array<u32, 4> ends{};
    for (size_t texel = 0; texel < 256 * 256; ++texel) {
        for (size_t channel = 0; channel < 4; ++channel) {
            s16 value;
            std::memcpy(&value, data.data() + texel * 8 + channel * 2, sizeof(value));
            low[channel] = (std::min)(low[channel], s32{value});
            high[channel] = (std::max)(high[channel], s32{value});
            sum[channel] += value;
            ends[channel] += (value <= -32767 || value == 32767) ? 1U : 0U;
        }
    }
    LOG_INFO(Render_Vulkan,
             "Mario Kart World water map {} ({}): r {}..{} mean {} ends {} | g {}..{} mean {} ends "
             "{} | b {}..{} mean {} ends {} | a {}..{} mean {} ends {}",
             index, name, low[0], high[0], sum[0] / 65536, ends[0], low[1], high[1],
             sum[1] / 65536, ends[1], low[2], high[2], sum[2] / 65536, ends[2], low[3], high[3],
             sum[3] / 65536, ends[3]);
    ++index;
}

} // namespace VideoCommon
