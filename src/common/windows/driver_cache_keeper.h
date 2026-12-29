// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace Common::Windows {

/// Cervin (owner 2026-12-29: Ocarina of Time prepared its shaders again at each launch). NVIDIA
/// keeps every Vulkan program's shaders in one folder, %LOCALAPPDATA%\NVIDIA\GLCache, and each
/// program that starts empties it whole when it is over that program's own limit, about 1 GB
/// unless changed. Cervin's own limit is 8 GB (nvidia_cache.h), so its preparation (1.6 GB for
/// Ocarina of Time) stayed until Steam or another game started. Reproduced 2026-12-29 with
/// vulkaninfo: 0.9 GB stays, 2.1 GB goes.
///
/// So Cervin keeps a second name (a hard link: no copy, no more space) for its cache files in
/// %LOCALAPPDATA%\Cervin\nvidia-cache, and gives them back to the driver before it is loaded. The
/// driver takes them as they were (a 7 s pipeline: 4 ms from the file put back). Another driver
/// version, files unused for 60 days and more than 7 GiB in all are not kept.
/// CERVIN_KEEP_DRIVER_CACHE=0: off. Nothing happens without an NVIDIA driver.

/// Before anything loads the Vulkan driver.
void RestoreDriverCache();

/// The cache files this process wrote to: after a preparation and when a game closes. Returns
/// what it did, for the log; empty when off.
std::string KeepDriverCache();

/// What RestoreDriverCache did, for the log (it runs before the log is open).
[[nodiscard]] const std::string& DriverCacheRestored();

/// The two above on given folders. `since`: files written before it are not this process's.
std::string RestoreDriverCacheIn(const std::filesystem::path& cache,
                                 const std::filesystem::path& store, const std::string& driver);
std::string KeepDriverCacheIn(const std::filesystem::path& cache,
                              const std::filesystem::path& store, const std::string& driver,
                              std::filesystem::file_time_type since, std::uintmax_t min_bytes);

} // namespace Common::Windows
