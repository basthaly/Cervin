// SPDX-License-Identifier: GPL-3.0-or-later

#include "common/windows/driver_cache_keeper.h"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <mutex>
#include <system_error>
#include <vector>

#include <windows.h>

namespace Common::Windows {
namespace {

namespace fs = std::filesystem;

/// Cervin's own limit in the driver is 8 GB: over it the driver would empty the folder again.
constexpr std::uintmax_t MaxKeptBytes = std::uintmax_t{7} << 30;
/// Smaller ones are built again in seconds.
constexpr std::uintmax_t MinKeptBytes = std::uintmax_t{64} << 20;
constexpr auto MaxUnused = std::chrono::hours{24 * 60};

std::mutex keeper_mutex;
std::string restored;
fs::file_time_type process_start = (fs::file_time_type::max)();

/// The driver's cache files: an index (.toc) beside each data file (.bin). Relative to `root`.
std::vector<fs::path> DataFiles(const fs::path& root) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it{root, ec}, end; !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        if (it->path().extension() == L".bin" && it->is_regular_file(entry_ec)) {
            files.push_back(it->path().lexically_relative(root));
        }
    }
    return files;
}

fs::path IndexOf(fs::path data) {
    return data.replace_extension(L".toc");
}

std::uintmax_t SizeOf(const fs::path& file) {
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    return ec ? 0 : size;
}

bool SameFile(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    return fs::equivalent(a, b, ec) && !ec;
}

bool RemovePair(const fs::path& data) {
    std::error_code ec;
    fs::remove(data, ec);
    if (ec) {
        return false; // open in another Cervin
    }
    fs::remove(IndexOf(data), ec);
    return !ec;
}

/// `to` names the same two files as `from`; both or neither.
bool LinkPair(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    if (!RemovePair(to)) {
        return false;
    }
    fs::create_hard_link(from, to, ec);
    if (ec) {
        return false;
    }
    fs::create_hard_link(IndexOf(from), IndexOf(to), ec);
    if (ec) {
        RemovePair(to);
        return false;
    }
    return true;
}

fs::path DriverFile(const fs::path& store) {
    return store / L"driver.txt";
}

std::string KeptDriver(const fs::path& store) {
    std::ifstream in(DriverFile(store), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

/// The NVIDIA display drivers' versions, or nothing without one.
std::string DriverVersions() {
    std::string versions;
    for (int i = 0; i < 32; ++i) {
        wchar_t key[128];
        swprintf_s(key,
                   L"SYSTEM\\CurrentControlSet\\Control\\Class\\"
                   L"{4d36e968-e325-11ce-bfc1-08002be10318}\\%04d",
                   i);
        wchar_t provider[64]{};
        DWORD size = sizeof(provider);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"ProviderName", RRF_RT_REG_SZ, nullptr, provider,
                         &size) != ERROR_SUCCESS ||
            _wcsicmp(provider, L"NVIDIA") != 0) {
            continue;
        }
        char version[64]{};
        size = sizeof(version);
        const std::wstring wide_key{key};
        const std::string narrow_key(wide_key.begin(), wide_key.end()); // ASCII
        if (RegGetValueA(HKEY_LOCAL_MACHINE, narrow_key.c_str(), "DriverVersion", RRF_RT_REG_SZ,
                         nullptr, version, &size) == ERROR_SUCCESS) {
            versions += version;
            versions += '\n';
        }
    }
    return versions;
}

struct Folders {
    fs::path cache;
    fs::path store;
    std::string driver;
};

/// Empty paths when there is nothing to do here.
const Folders& GetFolders() {
    static const Folders folders = [] {
        Folders result;
        const char* const off = std::getenv("CERVIN_KEEP_DRIVER_CACHE");
        const wchar_t* const local = _wgetenv(L"LOCALAPPDATA");
        if ((off != nullptr && off[0] == '0') || local == nullptr) {
            return result;
        }
        result.driver = DriverVersions();
        if (!result.driver.empty()) {
            result.cache = fs::path{local} / L"NVIDIA" / L"GLCache";
            result.store = fs::path{local} / L"Cervin" / L"nvidia-cache";
        }
        return result;
    }();
    return folders;
}

std::string Megabytes(std::uintmax_t bytes) {
    return std::to_string(bytes >> 20) + " MiB";
}

} // namespace

std::string RestoreDriverCacheIn(const fs::path& cache, const fs::path& store,
                                 const std::string& driver) {
    std::error_code ec;
    const auto files = DataFiles(store);
    if (files.empty()) {
        return "nothing kept yet";
    }
    if (KeptDriver(store) != driver) {
        fs::remove_all(store, ec);
        return "dropped: the driver changed";
    }
    std::uintmax_t total = 0;
    for (const auto& file : files) {
        total += SizeOf(store / file);
    }
    if (total > MaxKeptBytes) {
        fs::remove_all(store, ec);
        return "dropped: " + Megabytes(total) + " kept, over the limit";
    }
    std::string result;
    const auto now = fs::file_time_type::clock::now();
    for (const auto& file : files) {
        const auto kept = store / file;
        const auto target = cache / file;
        result += (result.empty() ? "" : ", ") + file.filename().string() + " " +
                  Megabytes(SizeOf(kept)) + " ";
        if (SameFile(kept, target) && SameFile(IndexOf(kept), IndexOf(target))) {
            result += "still there";
            continue;
        }
        const auto written = fs::last_write_time(kept, ec);
        if (ec || now - written > MaxUnused || !fs::exists(IndexOf(kept), ec)) {
            RemovePair(kept);
            result += "dropped (old or incomplete)";
            continue;
        }
        // Begun again since by a Cervin without this: the fuller one stays.
        const auto there = SizeOf(target);
        if (there >= SizeOf(kept)) {
            result += "left alone (" + Megabytes(there) + " there)";
            continue;
        }
        result += LinkPair(kept, target) ? "put back (the driver had emptied it)"
                                         : "not put back (in use, or not on the same disk)";
    }
    return result;
}

std::string KeepDriverCacheIn(const fs::path& cache, const fs::path& store,
                              const std::string& driver, fs::file_time_type since,
                              std::uintmax_t min_bytes) {
    std::error_code ec;
    if (fs::exists(store, ec) && KeptDriver(store) != driver) {
        fs::remove_all(store, ec);
    }
    std::string result;
    for (const auto& file : DataFiles(cache)) {
        const auto source = cache / file;
        const auto kept = store / file;
        const auto size = SizeOf(source);
        const auto written = fs::last_write_time(source, ec);
        if (ec || written < since || size < min_bytes || size < SizeOf(kept) ||
            !fs::exists(IndexOf(source), ec)) {
            continue;
        }
        result += (result.empty() ? "" : ", ") + file.filename().string() + " " + Megabytes(size);
        if (SameFile(kept, source) && SameFile(IndexOf(kept), IndexOf(source))) {
            result += " already kept";
            continue;
        }
        fs::create_directories(store, ec);
        std::ofstream{DriverFile(store), std::ios::binary | std::ios::trunc} << driver;
        result += LinkPair(source, kept) ? " kept" : " could not be kept";
    }
    return result.empty() ? "nothing new to keep" : result;
}

void RestoreDriverCache() {
    std::scoped_lock lock{keeper_mutex};
    process_start = fs::file_time_type::clock::now();
    const auto& folders = GetFolders();
    if (!folders.cache.empty()) {
        restored = RestoreDriverCacheIn(folders.cache, folders.store, folders.driver);
    }
}

const std::string& DriverCacheRestored() {
    return restored;
}

std::string KeepDriverCache() {
    std::scoped_lock lock{keeper_mutex};
    const auto& folders = GetFolders();
    if (folders.cache.empty()) {
        return {};
    }
    return KeepDriverCacheIn(folders.cache, folders.store, folders.driver, process_start,
                             MinKeptBytes);
}

} // namespace Common::Windows
