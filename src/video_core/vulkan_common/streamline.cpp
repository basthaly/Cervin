// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// NVIDIA DLSS through NVIDIA Streamline, with Streamline's manual hooking.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <fmt/format.h>

#include "common/fs/fs_util.h"
#include "common/fs/path_util.h"
#include "common/logging.h"
#include "common/settings.h"
#include "video_core/nx2_perf.h"
#include "video_core/vulkan_common/streamline.h"
#include "video_core/vulkan_common/streamline_api.h"

#include <sl_security.h>

#include <softpub.h>
#include <wintrust.h>

namespace Vulkan::Streamline {
namespace {

// A custom engine names itself with its own project id; an application id from NVIDIA is only
// needed without an engine type. Keep it fixed: the driver may key behaviour off it.
constexpr const char* PROJECT_ID = "8d3e2f9a-6b41-4c7e-9a52-1f0c3b7d5e64";
constexpr const wchar_t* INTERPOSER = L"sl.interposer.dll";
constexpr const wchar_t* MODEL = L"nvngx_dlss.dll";
constexpr const wchar_t* FRAME_GEN_MODEL = L"nvngx_dlssg.dll";
// The first DLSS with preset K.
constexpr u32 MIN_DLSS_MAJOR = 310;

using Version = std::array<u32, 4>;

struct State {
    HMODULE module{};
    Api api{};
    std::wstring plugin_dir;
    std::wstring model_dir;
    std::vector<std::string> instance_extensions;
    std::vector<std::string> device_extensions;
    bool started{};
    bool attached{};
    // DLSS Frame Generation: asked for at the start (sl.dlss_g, sl.reflex and sl.pcl loaded), then
    // working on the attached device.
    bool frame_gen_requested{};
    bool frame_gen{};
    u32 frame_gen_graphics_queues{};
    u32 frame_gen_compute_queues{};
    bool vsync_off_required{};
    PFun_slDLSSGSetOptions* dlssg_set_options{};
    PFun_slDLSSGGetState* dlssg_get_state{};
    PFun_slReflexSetOptions* reflex_set_options{};
    PFun_slReflexSleep* reflex_sleep{};
    PFun_slPCLSetMarker* pcl_set_marker{};
};

/// Frame generation's frames: indices from the GPU thread, the rest on the present thread.
struct FrameGenState {
    std::atomic<u32> next_index{1};
    std::atomic<u32> dlss_evaluations{}; ///< Since the last frame was taken
    std::atomic<u32> last_dlss_index{};
    // Present thread only.
    bool options_set{};
    sl::DLSSGMode mode{sl::DLSSGMode::eOff};
    u32 frames{};
    u32 frames_on{};
    u32 mode_changes{};
    bool status_logged{};
};

FrameGenState& GetFrameGen() {
    static FrameGenState state;
    return state;
}

State& GetState() {
    static State state;
    return state;
}

int LogLevel() {
    const char* const value = std::getenv("EDEN_NX2_DLSS_LOG");
    return value ? std::atoi(value) : 0;
}

int EnvInt(const char* name, int fallback) {
    const char* const value = std::getenv(name);
    return value && *value ? std::atoi(value) : fallback;
}

sl::float4x4 Identity() {
    sl::float4x4 matrix;
    matrix.setRow(0, {1.0f, 0.0f, 0.0f, 0.0f});
    matrix.setRow(1, {0.0f, 1.0f, 0.0f, 0.0f});
    matrix.setRow(2, {0.0f, 0.0f, 1.0f, 0.0f});
    matrix.setRow(3, {0.0f, 0.0f, 0.0f, 1.0f});
    return matrix;
}

/// Frame generation is asked for: the setting, and CERVIN_DLSS_FG=0 doesn't turn it off.
bool FrameGenWanted() {
    return Settings::values.frame_generation.GetValue() ==
               Settings::FrameGeneration::NvidiaDlss &&
           EnvInt("CERVIN_DLSS_FG", 1) != 0;
}

void LogFromStreamline(sl::LogType type, const char* message) {
    std::string_view text{message ? message : ""};
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    switch (type) {
    case sl::LogType::eError:
        LOG_ERROR(Render_Vulkan, "Streamline: {}", text);
        break;
    case sl::LogType::eWarn:
        LOG_WARNING(Render_Vulkan, "Streamline: {}", text);
        break;
    default:
        if (LogLevel() > 0) {
            LOG_INFO(Render_Vulkan, "Streamline: {}", text);
        }
        break;
    }
}

/// Where the user may put sl.interposer.dll: EDEN_STREAMLINE_DIR, the user folder's "streamline"
/// folder, then a "streamline" folder next to the executable.
std::vector<std::filesystem::path> SearchDirs() {
    std::vector<std::filesystem::path> dirs;
    if (const char* const dir = std::getenv("EDEN_STREAMLINE_DIR"); dir && *dir) {
        dirs.emplace_back(dir);
    }
    dirs.push_back(UserFolder());
    dirs.push_back(Common::FS::GetExeDirectory() / "streamline");
    return dirs;
}

template <typename T>
bool Resolve(HMODULE module, const char* name, T*& function) {
    function = reinterpret_cast<T*>(GetProcAddress(module, name));
    if (!function) {
        LOG_ERROR(Render_Vulkan, "sl.interposer.dll has no {}", name);
    }
    return function != nullptr;
}

std::optional<Version> ReadVersion(const std::filesystem::path& path) {
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (size == 0) {
        return std::nullopt;
    }
    std::vector<u8> data(size);
    VS_FIXEDFILEINFO* info{};
    UINT length = 0;
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || !info) {
        return std::nullopt;
    }
    return Version{HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
                   HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS)};
}

std::string VersionText(const std::filesystem::path& path) {
    const std::optional<Version> version = path.empty() ? std::nullopt : ReadVersion(path);
    if (!version) {
        return {};
    }
    const Version& v = *version;
    return v[3] == 0 ? fmt::format("{}.{}.{}", v[0], v[1], v[2])
                     : fmt::format("{}.{}.{}.{}", v[0], v[1], v[2], v[3]);
}

/// The NVIDIA app keeps every DLSS it downloads under ProgramData; pick the newest. `model` is
/// the NGX model folder: "dlss" (super resolution) or "dlssg" (frame generation).
std::filesystem::path FindAppModel(const wchar_t* model = L"dlss",
                                   u32 min_major = MIN_DLSS_MAJOR) {
    const wchar_t* const program_data = _wgetenv(L"ProgramData");
    if (!program_data) {
        return {};
    }
    const std::filesystem::path root =
        std::filesystem::path{program_data} / L"NVIDIA" / L"NGX" / L"models" / model / L"versions";
    std::filesystem::path best_path;
    Version best{};
    std::error_code ec;
    for (const auto& version_dir : std::filesystem::directory_iterator(root, ec)) {
        std::error_code files_ec;
        for (const auto& file :
             std::filesystem::directory_iterator(version_dir.path() / L"files", files_ec)) {
            if (file.path().extension() != L".bin") {
                continue;
            }
            const std::optional<Version> version = ReadVersion(file.path());
            if (version && (*version)[0] >= min_major && *version > best) {
                best = *version;
                best_path = file.path();
            }
        }
    }
    return best_path;
}

/// Copies the NVIDIA app's DLSS into our folder as nvngx_dlss.dll, the name Streamline loads.
std::filesystem::path UseAppModel(const DlssFiles& files) {
    const std::filesystem::path dir = UserFolder() / L"nvidia-app";
    const std::filesystem::path target = dir / MODEL;
    std::error_code ec;
    const bool current = std::filesystem::is_regular_file(target, ec) &&
                         std::filesystem::file_size(target, ec) ==
                             std::filesystem::file_size(files.app_model, ec) &&
                         ReadVersion(target) == ReadVersion(files.app_model);
    if (!current) {
        if (!IsSignedByNvidia(files.app_model)) {
            LOG_WARNING(Render_Vulkan, "The NVIDIA app's DLSS {} is not signed by NVIDIA",
                        Common::FS::PathToUTF8String(files.app_model));
            return {};
        }
        std::filesystem::create_directories(dir, ec);
        std::filesystem::copy_file(files.app_model, target,
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            LOG_WARNING(Render_Vulkan, "Could not copy the NVIDIA app's DLSS to {}: {}",
                        Common::FS::PathToUTF8String(target), ec.message());
            return {};
        }
    }
    if (!IsSignedByNvidia(target)) {
        LOG_WARNING(Render_Vulkan, "Cached DLSS {} is not signed by NVIDIA",
                    Common::FS::PathToUTF8String(target));
        return {};
    }
    return dir;
}

bool Load(State& state, const std::filesystem::path& path) {
    if (!IsStreamlineModule(path)) {
        LOG_ERROR(Render_Vulkan, "{} is not signed by NVIDIA; not loading it",
                  Common::FS::PathToUTF8String(path));
        return false;
    }
    state.module = LoadLibraryW(path.c_str());
    if (!state.module) {
        LOG_ERROR(Render_Vulkan, "Could not load {} (error {})", Common::FS::PathToUTF8String(path),
                  GetLastError());
        return false;
    }
    Api& api = state.api;
    const HMODULE m = state.module;
    if (Resolve(m, "slInit", api.init) && Resolve(m, "slShutdown", api.shutdown) &&
        Resolve(m, "slIsFeatureSupported", api.is_feature_supported) &&
        Resolve(m, "slGetFeatureRequirements", api.get_feature_requirements) &&
        Resolve(m, "slGetFeatureVersion", api.get_feature_version) &&
        Resolve(m, "slGetFeatureFunction", api.get_feature_function) &&
        Resolve(m, "slGetNewFrameToken", api.get_new_frame_token) &&
        Resolve(m, "slSetConstants", api.set_constants) &&
        Resolve(m, "slEvaluateFeature", api.evaluate_feature) &&
        Resolve(m, "slFreeResources", api.free_resources) &&
        Resolve(m, "slSetVulkanInfo", api.set_vulkan_info)) {
        // Frame generation only.
        api.set_tag_for_frame =
            reinterpret_cast<PFun_slSetTagForFrame*>(GetProcAddress(m, "slSetTagForFrame"));
        api.set_feature_loaded =
            reinterpret_cast<PFun_slSetFeatureLoaded*>(GetProcAddress(m, "slSetFeatureLoaded"));
        return true;
    }
    FreeLibrary(state.module);
    state.module = nullptr;
    state.api = {};
    return false;
}

std::vector<std::string> Names(uint32_t count, const char** names) {
    std::vector<std::string> result;
    for (uint32_t i = 0; i < count; ++i) {
        result.emplace_back(names[i]);
    }
    return result;
}

void AddUnique(std::vector<std::string>& list, const std::vector<std::string>& names) {
    for (const std::string& name : names) {
        if (std::ranges::find(list, name) == list.end()) {
            list.push_back(name);
        }
    }
}

std::string Joined(uint32_t count, const char** names) {
    std::string result;
    for (uint32_t i = 0; i < count; ++i) {
        result += fmt::format("{}{}", result.empty() ? "" : ", ", names[i]);
    }
    return result.empty() ? "none" : result;
}

/// Shuts Streamline down and unloads NVIDIA's models. slShutdown unloads Streamline's plugins but
/// leaves the models loaded, with the address of a sl.common function they call at the next start:
/// once Windows had loaded sl.common elsewhere, slSetVulkanInfo crashed there (result 24) and DLSS
/// was gone until Cervin was restarted, then exit crashed too (owner's log, 2026-12-27).
/// To call while the Vulkan device still exists.
sl::Result ShutDown(const Api& api) {
    const sl::Result result = api.shutdown();
    for (const wchar_t* const name : {FRAME_GEN_MODEL, MODEL}) {
        // Loaded twice a start with DLSS 310.9.
        u32 freed = 0;
        HMODULE module{};
        while (freed < 16 && (module = GetModuleHandleW(name)) != nullptr && FreeLibrary(module)) {
            ++freed;
        }
        if (GetModuleHandleW(name) != nullptr) {
            LOG_WARNING(Render_Vulkan, "{} is still loaded after Streamline stopped; DLSS may not "
                                       "start again until Cervin is restarted",
                        Common::FS::PathToUTF8String(std::filesystem::path{name}));
        }
    }
    return result;
}

/// Starts Streamline with DLSS, and with frame generation (DLSS-G, Reflex, PCL) if asked.
bool Init(State& state, bool frame_gen) {
    // Streamline's plugins come from the loader's folder or the NVIDIA app's downloads (OTA); the
    // DLSS model from the loader's folder, else the NVIDIA app's copy.
    const wchar_t* plugin_paths[] = {state.plugin_dir.c_str(), state.model_dir.c_str()};
    const sl::Feature dlss_only[] = {sl::kFeatureDLSS};
    const sl::Feature with_frame_gen[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G,
                                          sl::kFeatureReflex, sl::kFeaturePCL};
    sl::Preferences preferences{};
    preferences.logLevel = LogLevel() >= 2 ? sl::LogLevel::eVerbose : sl::LogLevel::eDefault;
    preferences.logMessageCallback = LogFromStreamline;
    preferences.pathsToPlugins = plugin_paths;
    preferences.numPathsToPlugins = state.model_dir.empty() ? 1 : 2;
    preferences.flags = sl::PreferenceFlags::eDisableCLStateTracking |
                        sl::PreferenceFlags::eUseManualHooking | sl::PreferenceFlags::eAllowOTA |
                        sl::PreferenceFlags::eLoadDownloadedPlugins;
    if (frame_gen) {
        // slSetTagForFrame: the depth and motion DLSS-G reads at the present.
        preferences.flags |= sl::PreferenceFlags::eUseFrameBasedResourceTagging;
        preferences.featuresToLoad = with_frame_gen;
        preferences.numFeaturesToLoad = static_cast<uint32_t>(std::size(with_frame_gen));
    } else {
        preferences.featuresToLoad = dlss_only;
        preferences.numFeaturesToLoad = 1;
    }
    preferences.engine = sl::EngineType::eCustom;
    preferences.engineVersion = "1.0";
    preferences.projectId = PROJECT_ID;
    preferences.renderAPI = sl::RenderAPI::eVulkan;
    const Api& api = state.api;
    if (const sl::Result result = api.init(preferences, sl::kSDKVersion);
        result != sl::Result::eOk) {
        LOG_ERROR(Render_Vulkan, "NVIDIA Streamline failed to start (result {}); using FSR 3.1",
                  static_cast<int>(result));
        return false;
    }
    sl::FeatureRequirements requirements{};
    if (const sl::Result result = api.get_feature_requirements(sl::kFeatureDLSS, requirements);
        result != sl::Result::eOk) {
        LOG_WARNING(Render_Vulkan,
                    "Streamline found no DLSS plugin (result {}); put sl.dlss.dll next to "
                    "sl.interposer.dll or install the NVIDIA app. Using FSR 3.1",
                    static_cast<int>(result));
        ShutDown(api);
        return false;
    }
    if (requirements.vkNumComputeQueuesRequired != 0 ||
        requirements.vkNumGraphicsQueuesRequired != 0) {
        LOG_WARNING(Render_Vulkan, "This DLSS wants extra Vulkan queues; using FSR 3.1");
        ShutDown(api);
        return false;
    }
    state.instance_extensions =
        Names(requirements.vkNumInstanceExtensions, requirements.vkInstanceExtensions);
    state.device_extensions =
        Names(requirements.vkNumDeviceExtensions, requirements.vkDeviceExtensions);
    state.frame_gen_requested = false;
    state.frame_gen_graphics_queues = 0;
    state.frame_gen_compute_queues = 0;
    if (frame_gen) {
        if (!api.set_tag_for_frame || !api.set_feature_loaded) {
            LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: this sl.interposer.dll is too old "
                                       "(no slSetTagForFrame); off");
            ShutDown(api);
            return false;
        }
        sl::FeatureRequirements generation{};
        const sl::Result result = api.get_feature_requirements(sl::kFeatureDLSS_G, generation);
        if (result != sl::Result::eOk ||
            !(generation.flags & sl::FeatureRequirementFlags::eVulkanSupported)) {
            LOG_WARNING(Render_Vulkan,
                        "DLSS Frame Generation: Streamline found no sl.dlss_g.dll for Vulkan "
                        "(result {}); put it next to sl.interposer.dll or install the NVIDIA app. "
                        "Off",
                        static_cast<int>(result));
            ShutDown(api);
            return false;
        }
        state.vsync_off_required = generation.flags & sl::FeatureRequirementFlags::eVSyncOffRequired;
        state.frame_gen_graphics_queues = generation.vkNumGraphicsQueuesRequired;
        state.frame_gen_compute_queues = generation.vkNumComputeQueuesRequired;
        AddUnique(state.instance_extensions,
                  Names(generation.vkNumInstanceExtensions, generation.vkInstanceExtensions));
        AddUnique(state.device_extensions,
                  Names(generation.vkNumDeviceExtensions, generation.vkDeviceExtensions));
        LOG_INFO(Render_Vulkan,
                 "DLSS Frame Generation asks for {} graphics and {} compute queues, {} optical "
                 "flow queues (interop optical flow without), device extensions: {}; Vulkan 1.2 "
                 "features: {}; 1.3 features: {}",
                 generation.vkNumGraphicsQueuesRequired, generation.vkNumComputeQueuesRequired,
                 generation.vkNumOpticalFlowQueuesRequired,
                 Joined(generation.vkNumDeviceExtensions, generation.vkDeviceExtensions),
                 Joined(generation.vkNumFeatures12, generation.vkFeatures12),
                 Joined(generation.vkNumFeatures13, generation.vkFeatures13));
        for (const sl::Feature feature : {sl::kFeatureReflex, sl::kFeaturePCL}) {
            sl::FeatureRequirements more{};
            if (api.get_feature_requirements(feature, more) != sl::Result::eOk) {
                continue;
            }
            state.frame_gen_graphics_queues += more.vkNumGraphicsQueuesRequired;
            state.frame_gen_compute_queues += more.vkNumComputeQueuesRequired;
            AddUnique(state.instance_extensions,
                      Names(more.vkNumInstanceExtensions, more.vkInstanceExtensions));
            AddUnique(state.device_extensions,
                      Names(more.vkNumDeviceExtensions, more.vkDeviceExtensions));
        }
        state.frame_gen_requested = true;
    }
    // The KHR and EXT buffer device address extensions can't both be enabled.
    const auto& device_extensions = state.device_extensions;
    if (std::ranges::find(device_extensions, VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME) !=
        device_extensions.end()) {
        std::erase(state.device_extensions, VK_EXT_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);
    }
    return true;
}

/// DLSS-G turned out unusable on the device: unload it (and Reflex and PCL with it).
void UnloadFrameGen(State& state) {
    if (state.api.set_feature_loaded) {
        for (const sl::Feature feature : {sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL}) {
            state.api.set_feature_loaded(feature, false);
        }
    }
    state.frame_gen = false;
}

template <typename T>
bool FeatureFunction(const Api& api, sl::Feature feature, const char* name, T*& function) {
    void* address{};
    if (api.get_feature_function(feature, name, address) != sl::Result::eOk || !address) {
        LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: Streamline has no {}", name);
        return false;
    }
    function = reinterpret_cast<T*>(address);
    return true;
}

} // Anonymous namespace

std::filesystem::path UserFolder() {
    return Common::FS::GetEdenPath(Common::FS::EdenPath::StreamlineDir);
}

bool IsStreamlineModule(const std::filesystem::path& path) {
    return sl::security::verifyEmbeddedSignature(path.c_str());
}

bool IsSignedByNvidia(const std::filesystem::path& path) {
    const std::wstring file_path = std::filesystem::absolute(path).wstring();
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof(file);
    file.pcwszFilePath = file_path.c_str();
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.fdwRevocationChecks = WTD_REVOKE_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID action = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    bool valid = WinVerifyTrust(nullptr, &action, &data) == ERROR_SUCCESS;
    if (valid) {
        CRYPT_PROVIDER_DATA* const provider = WTHelperProvDataFromStateData(data.hWVTStateData);
        CRYPT_PROVIDER_SGNR* const signer =
            provider ? WTHelperGetProvSignerFromChain(provider, 0, FALSE, 0) : nullptr;
        CRYPT_PROVIDER_CERT* const cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
        wchar_t name[128]{};
        valid = cert &&
                CertGetNameStringW(cert->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, name,
                                   static_cast<DWORD>(std::size(name))) > 1 &&
                std::wstring_view{name} == L"NVIDIA Corporation";
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &action, &data);
    return valid;
}

DlssFiles FindDlssFiles() {
    DlssFiles files;
    files.folder = UserFolder();
    std::error_code ec;
    for (const std::filesystem::path& dir : SearchDirs()) {
        if (std::filesystem::is_regular_file(dir / INTERPOSER, ec)) {
            files.folder = dir;
            files.interposer = dir / INTERPOSER;
            break;
        }
    }
    if (std::filesystem::is_regular_file(files.folder / MODEL, ec)) {
        files.model = files.folder / MODEL;
    }
    files.app_model = FindAppModel();
    files.interposer_version = VersionText(files.interposer);
    files.model_version = VersionText(files.model);
    files.app_model_version = VersionText(files.app_model);
    return files;
}

bool Start() {
    State& state = GetState();
    if (state.started) {
        return true;
    }
    if (!Settings::values.nvidia_dlss.GetValue()) {
        return false;
    }
    if (!state.module) {
        const DlssFiles files = FindDlssFiles();
        if (!files.model.empty() && !IsSignedByNvidia(files.model)) {
            LOG_WARNING(Render_Vulkan, "DLSS model {} is not signed by NVIDIA; using FSR 3.1",
                        Common::FS::PathToUTF8String(files.model));
            return false;
        }
        if (files.interposer.empty()) {
            LOG_WARNING(Render_Vulkan,
                        "NVIDIA DLSS is on, but sl.interposer.dll (NVIDIA Streamline) is not in "
                        "{} (the Graphics settings can download it); using FSR 3.1",
                        Common::FS::PathToUTF8String(files.folder));
            return false;
        }
        if (!Load(state, files.interposer)) {
            return false;
        }
        state.plugin_dir = files.folder.wstring();
        state.model_dir.clear();
        if (files.model.empty() && !files.app_model.empty()) {
            if (const std::filesystem::path dir = UseAppModel(files); !dir.empty()) {
                state.model_dir = dir.wstring();
                LOG_INFO(Render_Vulkan, "Using the NVIDIA app's DLSS {}", files.app_model_version);
            }
        } else if (files.model.empty()) {
            LOG_WARNING(Render_Vulkan, "No nvngx_dlss.dll in {} and no DLSS from the NVIDIA app",
                        Common::FS::PathToUTF8String(files.folder));
        }
    }

    // DLSS Frame Generation's model (nvngx_dlssg.dll; NGX said "DLSS-G is not available" without
    // it, 2026-12-07): the loader's folder's, else the NVIDIA app's newest, copied beside the app's
    // DLSS under the name NGX loads.
    if (FrameGenWanted()) {
        std::error_code ec;
        const std::filesystem::path loader_folder{state.plugin_dir};
        if (!std::filesystem::is_regular_file(loader_folder / FRAME_GEN_MODEL, ec)) {
            const std::filesystem::path source = FindAppModel(L"dlssg", 0);
            const std::filesystem::path dir = UserFolder() / L"nvidia-app";
            const std::filesystem::path target = dir / FRAME_GEN_MODEL;
            if (source.empty()) {
                LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: no nvngx_dlssg.dll in {} and no "
                                           "frame generation model from the NVIDIA app",
                            Common::FS::PathToUTF8String(loader_folder));
            } else if (!IsSignedByNvidia(source)) {
                LOG_WARNING(Render_Vulkan, "The NVIDIA app's frame generation model {} is not "
                                           "signed by NVIDIA",
                            Common::FS::PathToUTF8String(source));
            } else {
                const bool current = std::filesystem::is_regular_file(target, ec) &&
                                     std::filesystem::file_size(target, ec) ==
                                         std::filesystem::file_size(source, ec) &&
                                     ReadVersion(target) == ReadVersion(source);
                if (!current) {
                    std::filesystem::create_directories(dir, ec);
                    std::filesystem::copy_file(source, target,
                                               std::filesystem::copy_options::overwrite_existing,
                                               ec);
                }
                if (std::filesystem::is_regular_file(target, ec) && IsSignedByNvidia(target)) {
                    state.model_dir = dir.wstring();
                    LOG_INFO(Render_Vulkan, "Using the NVIDIA app's frame generation model {}",
                             VersionText(target));
                } else {
                    LOG_WARNING(Render_Vulkan, "Could not copy the NVIDIA app's frame generation "
                                               "model to {}",
                                Common::FS::PathToUTF8String(target));
                }
            }
        }
    }

    // With frame generation when asked for, else (or when its plugin is missing) DLSS alone.
    if (!(FrameGenWanted() && Init(state, true)) && !Init(state, false)) {
        return false;
    }
    const Api& api = state.api;
    sl::FeatureVersion version{};
    api.get_feature_version(sl::kFeatureDLSS, version);
    LOG_INFO(Render_Vulkan, "NVIDIA Streamline {} started from {} (DLSS {})",
             version.versionSL.toStr(),
             Common::FS::PathToUTF8String(std::filesystem::path{state.plugin_dir}),
             version.versionNGX.toStr());
    if (state.frame_gen_requested) {
        LOG_INFO(Render_Vulkan, "DLSS Frame Generation loaded: {} extra graphics family queues",
                 state.frame_gen_graphics_queues + state.frame_gen_compute_queues);
    }
    state.started = true;
    return true;
}

bool WantsDevice() {
    const State& state = GetState();
    return state.started && !state.attached;
}

std::vector<std::string> InstanceExtensions() {
    const State& state = GetState();
    return state.started ? state.instance_extensions : std::vector<std::string>{};
}

std::vector<std::string> DeviceExtensions() {
    const State& state = GetState();
    return state.started ? state.device_extensions : std::vector<std::string>{};
}

u32 ExtraGraphicsQueues() {
    const State& state = GetState();
    return state.started && state.frame_gen_requested
               ? state.frame_gen_graphics_queues + state.frame_gen_compute_queues
               : 0;
}

bool AttachDevice(VkInstance instance, VkPhysicalDevice physical, VkDevice device,
                  u32 graphics_family, u32 first_extra_queue, bool extra_queues_made,
                  vk::DeviceDispatch& dld) {
    State& state = GetState();
    if (!WantsDevice()) {
        return false;
    }
    sl::VulkanInfo info{};
    info.device = device;
    info.instance = instance;
    info.physicalDevice = physical;
    info.computeQueueFamily = graphics_family;
    info.graphicsQueueFamily = graphics_family;
    // DLSS-G's queues come after the renderer's in the graphics family: its graphics queues, then
    // its compute queues (the graphics family computes too).
    const bool frame_gen_queues = state.frame_gen_requested && extra_queues_made;
    if (frame_gen_queues) {
        info.graphicsQueueIndex = first_extra_queue;
        info.computeQueueIndex = first_extra_queue + state.frame_gen_graphics_queues;
    }
    if (const sl::Result result = state.api.set_vulkan_info(info); result != sl::Result::eOk) {
        LOG_ERROR(Render_Vulkan, "Streamline did not take the Vulkan device (result {})",
                  static_cast<int>(result));
        Stop();
        return false;
    }
    sl::AdapterInfo adapter{};
    adapter.vkPhysicalDevice = physical;
    if (const sl::Result result = state.api.is_feature_supported(sl::kFeatureDLSS, adapter);
        result != sl::Result::eOk) {
        LOG_WARNING(Render_Vulkan,
                    "NVIDIA DLSS is not supported on this GPU or driver (Streamline result {}); "
                    "using FSR 3.1",
                    static_cast<int>(result));
        Stop();
        return false;
    }
    // Manual hooking: Streamline does its per-frame work in these.
    const auto hook = [&](auto& function, const char* name) {
        if (const FARPROC proxy = GetProcAddress(state.module, name)) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(proxy);
        } else {
            LOG_WARNING(Render_Vulkan, "sl.interposer.dll has no {}", name);
        }
    };
    hook(dld.vkCreateSwapchainKHR, "vkCreateSwapchainKHR");
    hook(dld.vkDestroySwapchainKHR, "vkDestroySwapchainKHR");
    hook(dld.vkGetSwapchainImagesKHR, "vkGetSwapchainImagesKHR");
    hook(dld.vkAcquireNextImageKHR, "vkAcquireNextImageKHR");
    hook(dld.vkQueuePresentKHR, "vkQueuePresentKHR");
    hook(dld.vkDeviceWaitIdle, "vkDeviceWaitIdle");
    state.attached = true;
    LOG_INFO(Render_Vulkan, "NVIDIA DLSS is available through Streamline");

    if (state.frame_gen_requested) {
        const Api& api = state.api;
        sl::Result result = sl::Result::eOk;
        if (!frame_gen_queues) {
            LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: the graphics family has too few "
                                       "queues for it; off");
            UnloadFrameGen(state);
        } else if (result = api.is_feature_supported(sl::kFeatureDLSS_G, adapter);
                   result != sl::Result::eOk) {
            LOG_WARNING(Render_Vulkan,
                        "DLSS Frame Generation is not supported here (Streamline result {}{}); "
                        "off",
                        static_cast<int>(result),
                        result == sl::Result::eErrorNoSupportedAdapterFound
                            ? ": it needs a GeForce RTX 40 or 50"
                        : result == sl::Result::eErrorDriverOutOfDate ? ": update the NVIDIA driver"
                        : result == sl::Result::eErrorOSOutOfDate
                            ? ": Windows 10 20H1 or later, with hardware-accelerated GPU "
                              "scheduling"
                            : "");
            UnloadFrameGen(state);
        } else if (!FeatureFunction(api, sl::kFeatureDLSS_G, "slDLSSGSetOptions",
                                    state.dlssg_set_options) ||
                   !FeatureFunction(api, sl::kFeatureDLSS_G, "slDLSSGGetState",
                                    state.dlssg_get_state) ||
                   !FeatureFunction(api, sl::kFeatureReflex, "slReflexSetOptions",
                                    state.reflex_set_options) ||
                   !FeatureFunction(api, sl::kFeatureReflex, "slReflexSleep",
                                    state.reflex_sleep) ||
                   !FeatureFunction(api, sl::kFeaturePCL, "slPCLSetMarker",
                                    state.pcl_set_marker)) {
            UnloadFrameGen(state);
        } else {
            // DLSS-G needs Reflex on (DLSSGStatus::eFailReflexNotDetectedAtRuntime otherwise).
            sl::ReflexOptions reflex{};
            reflex.mode = EnvInt("CERVIN_DLSS_FG_REFLEX", 1) >= 2 ? sl::ReflexMode::eLowLatencyWithBoost
                                                                  : sl::ReflexMode::eLowLatency;
            result = state.reflex_set_options(reflex);
            if (result != sl::Result::eOk) {
                LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: Reflex did not start (result "
                                           "{})",
                            static_cast<int>(result));
            }
            FrameGenState& frames = GetFrameGen();
            frames.options_set = false;
            frames.mode = sl::DLSSGMode::eOff;
            state.frame_gen = true;
            LOG_INFO(Render_Vulkan,
                     "DLSS Frame Generation is available (queues {} to {} of graphics family {}); "
                     "it runs in games that use DLSS",
                     first_extra_queue, first_extra_queue + ExtraGraphicsQueues() - 1,
                     graphics_family);
        }
    }
    return true;
}

bool IsDlssAvailable() {
    const State& state = GetState();
    return state.started && state.attached;
}

void Stop() {
    State& state = GetState();
    if (!state.started) {
        return;
    }
    const sl::Result result = ShutDown(state.api);
    state.started = false;
    state.attached = false;
    state.frame_gen = false;
    state.frame_gen_requested = false;
    LOG_INFO(Render_Vulkan, "NVIDIA Streamline stopped (result {})", static_cast<int>(result));
}

const Api& GetApi() {
    return GetState().api;
}

bool IsFrameGenLoaded() {
    const State& state = GetState();
    return state.started && state.attached && state.frame_gen;
}

bool FrameGenNeedsVsyncOff() {
    const State& state = GetState();
    // Streamline's guide: on Vulkan, frame generation doesn't do v-sync.
    return IsFrameGenLoaded() && (state.vsync_off_required || EnvInt("CERVIN_DLSS_FG_VSYNC", 0) == 0);
}

VkSurfaceKHR RecreateSurface(VkInstance instance, void* hwnd) {
    State& state = GetState();
    if (!IsFrameGenLoaded() || !hwnd) {
        return VK_NULL_HANDLE;
    }
    const auto create = reinterpret_cast<PFN_vkCreateWin32SurfaceKHR>(
        GetProcAddress(state.module, "vkCreateWin32SurfaceKHR"));
    if (!create) {
        LOG_WARNING(Render_Vulkan, "sl.interposer.dll has no vkCreateWin32SurfaceKHR");
        return VK_NULL_HANDLE;
    }
    const VkWin32SurfaceCreateInfoKHR info{
        .sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR,
        .pNext = nullptr,
        .flags = 0,
        .hinstance = GetModuleHandleW(nullptr),
        .hwnd = static_cast<HWND>(hwnd),
    };
    VkSurfaceKHR surface{};
    if (const VkResult result = create(instance, &info, nullptr, &surface); result != VK_SUCCESS) {
        LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: Streamline's surface failed ({})",
                    static_cast<int>(result));
        return VK_NULL_HANDLE;
    }
    return surface;
}

u32 NewFrameIndex() {
    return GetFrameGen().next_index.fetch_add(1, std::memory_order_relaxed);
}

void NoteDlssEvaluation(u32 index) {
    FrameGenState& frames = GetFrameGen();
    frames.last_dlss_index.store(index, std::memory_order_relaxed);
    frames.dlss_evaluations.fetch_add(1, std::memory_order_relaxed);
}

FrameGenFrame TakeFrame(u32 left, u32 top, u32 width, u32 height) {
    if (!IsFrameGenLoaded()) {
        return {};
    }
    FrameGenState& frames = GetFrameGen();
    const u32 evaluations = frames.dlss_evaluations.exchange(0, std::memory_order_relaxed);
    FrameGenFrame frame{
        .left = left,
        .top = top,
        .width = width,
        .height = height,
    };
    frame.valid = true;
    // More than one evaluation (two players' views): no single depth and motion for the frame.
    frame.dlss = evaluations == 1;
    frame.index = frame.dlss ? frames.last_dlss_index.load(std::memory_order_relaxed)
                             : NewFrameIndex();
    return frame;
}

namespace {

sl::FrameToken* Token(const FrameGenFrame& frame) {
    sl::FrameToken* token{};
    const uint32_t index = frame.index;
    if (GetState().api.get_new_frame_token(token, &index) != sl::Result::eOk) {
        return nullptr;
    }
    return token;
}

void Marker(sl::PCLMarker marker, const FrameGenFrame& frame) {
    if (!frame.valid || !IsFrameGenLoaded()) {
        return;
    }
    if (sl::FrameToken* const token = Token(frame)) {
        GetState().pcl_set_marker(marker, *token);
    }
}

void SetMode(sl::DLSSGMode mode) {
    State& state = GetState();
    FrameGenState& frames = GetFrameGen();
    if (frames.options_set && frames.mode == mode) {
        return;
    }
    sl::DLSSGOptions options{};
    options.mode = mode;
    options.numFramesToGenerate = 1;
    // Off in menus and loading screens only suspends it: no reallocation when it comes back.
    options.flags = sl::DLSSGFlags::eRetainResourcesWhenOff;
    const sl::Result result = state.dlssg_set_options(sl::ViewportHandle{0u}, options);
    if (result != sl::Result::eOk) {
        static u32 failures = 0;
        if (++failures <= 5) {
            LOG_WARNING(Render_Vulkan, "DLSS Frame Generation: slDLSSGSetOptions failed ({})",
                        static_cast<int>(result));
        }
        return;
    }
    frames.options_set = true;
    frames.mode = mode;
    if (++frames.mode_changes <= 10) {
        LOG_INFO(Render_Vulkan, "DLSS Frame Generation {}", mode == sl::DLSSGMode::eOn
                                                                ? "on (the game's frames use DLSS)"
                                                                : "off (no DLSS this frame)");
    }
}

} // Anonymous namespace

void FrameGenBeforeSubmit(const FrameGenFrame& frame, VkCommandBuffer cmdbuf) {
    if (!frame.valid || !IsFrameGenLoaded()) {
        return;
    }
    State& state = GetState();
    sl::FrameToken* const token = Token(frame);
    if (!token) {
        return;
    }
    // Reflex wants its sleep every frame, even off. The present thread is where the frame starts
    // for it: emulation itself is not held.
    if (EnvInt("CERVIN_DLSS_FG_SLEEP", 1) != 0) {
        state.reflex_sleep(*token);
    }
    state.pcl_set_marker(sl::PCLMarker::eSimulationStart, *token);
    state.pcl_set_marker(sl::PCLMarker::eSimulationEnd, *token);
    state.pcl_set_marker(sl::PCLMarker::eRenderSubmitStart, *token);
    const bool on = frame.dlss && Settings::values.frame_generation.GetValue() ==
                                      Settings::FrameGeneration::NvidiaDlss;
    const sl::ViewportHandle viewport{0u};
    if (!frame.dlss) {
        // No DLSS evaluation set this frame's constants: Streamline still looks for them.
        sl::Constants constants{};
        constants.cameraViewToClip = Identity();
        constants.clipToCameraView = Identity();
        constants.clipToLensClip = Identity();
        constants.clipToPrevClip = Identity();
        constants.prevClipToClip = Identity();
        constants.jitterOffset = {0.0f, 0.0f};
        constants.mvecScale = {1.0f, 1.0f};
        constants.cameraPinholeOffset = {0.0f, 0.0f};
        constants.cameraPos = {0.0f, 0.0f, 0.0f};
        constants.cameraUp = {0.0f, 1.0f, 0.0f};
        constants.cameraRight = {1.0f, 0.0f, 0.0f};
        constants.cameraFwd = {0.0f, 0.0f, 1.0f};
        constants.cameraNear = 0.1f;
        constants.cameraFar = 1000.0f;
        constants.cameraFOV = 1.0f;
        constants.cameraAspectRatio =
            frame.height ? static_cast<float>(frame.width) / static_cast<float>(frame.height) : 1.0f;
        constants.depthInverted = sl::eFalse;
        constants.cameraMotionIncluded = sl::eTrue;
        constants.motionVectors3D = sl::eFalse;
        constants.reset = sl::eTrue;
        constants.motionVectorsJittered = sl::eFalse;
        state.api.set_constants(constants, *token, viewport);
    } else if (frame.width != 0 && frame.height != 0) {
        // Where the game is in the backbuffer (the rest is the letterbox, copied as it is).
        const sl::Extent area{frame.top, frame.left, frame.width, frame.height};
        const sl::ResourceTag backbuffer{nullptr, sl::kBufferTypeBackbuffer,
                                         sl::ResourceLifecycle{}, &area};
        state.api.set_tag_for_frame(*token, viewport, &backbuffer, 1,
                                    reinterpret_cast<sl::CommandBuffer*>(cmdbuf));
    }
    SetMode(on ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff);
}

void FrameGenAfterSubmit(const FrameGenFrame& frame) {
    Marker(sl::PCLMarker::eRenderSubmitEnd, frame);
}

void FrameGenPresentStart(const FrameGenFrame& frame) {
    Marker(sl::PCLMarker::ePresentStart, frame);
}

void FrameGenPresentEnd(const FrameGenFrame& frame) {
    if (!frame.valid || !IsFrameGenLoaded()) {
        return;
    }
    Marker(sl::PCLMarker::ePresentEnd, frame);
    State& state = GetState();
    FrameGenState& frames = GetFrameGen();
    ++frames.frames;
    if (frames.mode == sl::DLSSGMode::eOn) {
        ++frames.frames_on;
        VideoCommon::Nx2Perf::g_frame_gen_present_ns.store(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count(),
            std::memory_order_relaxed);
    }
    // What DLSS-G reports: right away the first time it is on, then every 600 frames.
    const bool first = !frames.status_logged && frames.frames_on >= 30;
    if (!first && frames.frames < 600) {
        return;
    }
    sl::DLSSGState status{};
    if (state.dlssg_get_state(sl::ViewportHandle{0u}, status, nullptr) == sl::Result::eOk) {
        LOG_INFO(Render_Vulkan,
                 "DLSS Frame Generation: on for {} of the last {} frames; status {:#x}{}; {} "
                 "frames shown since the last report; up to {} made-up frames per frame; "
                 "about {} MiB",
                 frames.frames_on, frames.frames, static_cast<u32>(status.status),
                 status.status == sl::DLSSGStatus::eOk ? " (ok)"
                 : (static_cast<u32>(status.status) &
                    static_cast<u32>(sl::DLSSGStatus::eFailResolutionTooLow))
                     ? " (resolution too low)"
                 : (static_cast<u32>(status.status) &
                    static_cast<u32>(sl::DLSSGStatus::eFailReflexNotDetectedAtRuntime))
                     ? " (Reflex not detected)"
                 : (static_cast<u32>(status.status) &
                    static_cast<u32>(sl::DLSSGStatus::eFailCommonConstantsInvalid))
                     ? " (constants invalid)"
                     : "",
                 status.numFramesActuallyPresented, status.numFramesToGenerateMax,
                 status.estimatedVRAMUsageInBytes >> 20);
    }
    frames.status_logged = true;
    if (!first) {
        frames.frames = 0;
        frames.frames_on = 0;
    }
}

void FrameGenOff() {
    if (IsFrameGenLoaded()) {
        SetMode(sl::DLSSGMode::eOff);
    }
}

} // namespace Vulkan::Streamline
