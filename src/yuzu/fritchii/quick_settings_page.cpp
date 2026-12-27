// SPDX-License-Identifier: GPL-3.0-or-later

#include "yuzu/fritchii/quick_settings_page.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>

#include <fmt/format.h>

#include <QRegularExpression>
#include <QTimer>
#include <QQmlContext>
#include <QQuickWidget>
#include <QUrl>

#include "common/fs/path_util.h"
#include "common/game_presets.h"
#include "common/logging.h"
#include "common/settings.h"
#include "qt_common/config/uisettings.h"
#include "yuzu/fritchii/setting_details.h"

namespace FritchiiUi {
namespace {

constexpr u64 OcarinaOfTime = 0x0400486024DEC000ULL;

enum CategoryId {
    Graphics, Games, Audio, System, General, Controls, Network, Folders, Interface, Shortcuts
};
enum LevelId { Essential, Advanced, Expert };

template <typename T>
std::string Value(T value) {
    return std::to_string(static_cast<u32>(value));
}

template <typename T>
std::vector<std::string> Values(std::initializer_list<T> values) {
    std::vector<std::string> out;
    for (const T value : values) {
        out.push_back(Value(value));
    }
    return out;
}

QString Label(QString text) {
    text = text.trimmed();
    while (text.endsWith(QLatin1Char(':'))) {
        text.chop(1);
    }
    return text.trimmed();
}

} // namespace

QuickSettingsBridge::QuickSettingsBridge(QObject* parent, Hooks hooks_)
    : QObject(parent), hooks{std::move(hooks_)} {
    translations = ConfigurationShared::InitializeTranslations(this);
    enumerations = ConfigurationShared::ComboboxEnumeration(this);
    // The classic dialog fills VSync from the card's present modes, so the shared list has no
    // names for it: the row was missing and the recommendations said "3" (owner 2026-12-06).
    enumerations->try_emplace(
        Settings::EnumMetadata<Settings::VSyncMode>::Index(),
        ConfigurationShared::ComboboxTranslations{
            {static_cast<u32>(Settings::VSyncMode::Immediate), tr("Off (Immediate)")},
            {static_cast<u32>(Settings::VSyncMode::Mailbox), tr("Mailbox")},
            {static_cast<u32>(Settings::VSyncMode::Fifo), tr("On (FIFO)")},
            {static_cast<u32>(Settings::VSyncMode::FifoRelaxed), tr("FIFO Relaxed")}});

    auto& v = Settings::values;
    auto& ui = UISettings::values;
    const auto add = [this](Settings::BasicSetting& setting, int category_, int level_,
                            bool global_only = false) {
        entries.push_back({&setting, category_, level_, global_only, {}, {}});
    };
    // Settings without a translation of their own: named here.
    const auto named = [this](Settings::BasicSetting& setting, int category_, const QString& label,
                              const QString& description) {
        entries.push_back({&setting, category_, Essential, true, label, description});
    };
    // Graphics, essentials: what changes the game the most.
    add(v.resolution_setup, Graphics, Essential);
    add(v.nvidia_dlss, Graphics, Essential, true);
    add(v.nvidia_dlss_quality, Graphics, Essential);
    add(v.use_docked_mode, Graphics, Essential);
    add(v.vsync_mode, Graphics, Essential);
    add(v.frame_generation, Graphics, Essential);
    add(v.astc_recompression, Graphics, Essential);
    add(v.vram_usage_mode, Graphics, Essential);
    add(v.use_speed_limit, Graphics, Essential);
    add(v.renderer_backend, Graphics, Essential, true);
    add(v.vulkan_device, Graphics, Essential, true);
    add(v.fullscreen_mode, Graphics, Essential, true);
    // Games (owner 2026-11-30: apart from the settings for every game): each game under its
    // name, its options in parts (owner 2026-12-06: "c'est rangé tout en bordel"). A game's
    // scope, and the game's page, show only its own.
    const auto game_option = [this](Settings::BasicSetting& setting, u64 game,
                                    const QString& group) {
        entries.push_back({&setting, Games, Essential, false, {}, {}, game, group});
    };
    const QString frame_rate = tr("Frame rate");
    const QString picture = tr("Picture");
    game_option(v.oot_30fps, OcarinaOfTime, frame_rate);
    game_option(v.oot_high_refresh_cap, OcarinaOfTime, frame_rate);
    game_option(v.oot_anti_aliasing, OcarinaOfTime, picture);
    game_option(v.oot_dlss_jitter, OcarinaOfTime, picture);
    game_option(v.oot_texture_sharpness, OcarinaOfTime, picture);
    game_option(v.oot_lod_bias_custom, OcarinaOfTime, picture);
    game_option(v.oot_movie_upscale, OcarinaOfTime, tr("Videos"));
    game_option(v.occlusion_speedup, OcarinaOfTime, tr("Performance"));
    game_option(v.mkw_30fps, Settings::MarioKartWorldProgramId, frame_rate);
    game_option(v.mkw_dynamic_fps, Settings::MarioKartWorldProgramId, frame_rate);
    // Graphics, advanced.
    add(v.nvidia_dlss_preset, Graphics, Advanced);
    add(v.anti_aliasing, Graphics, Advanced);
    add(v.scaling_filter, Graphics, Advanced);
    add(v.fsr_sharpening_slider, Graphics, Advanced);
    add(v.max_anisotropy, Graphics, Advanced);
    add(v.gpu_accuracy, Graphics, Advanced);
    add(v.accelerate_astc, Graphics, Advanced);
    add(v.use_asynchronous_shaders, Graphics, Advanced);
    add(v.use_asynchronous_gpu_emulation, Graphics, Advanced);
    add(v.use_reactive_flushing, Graphics, Advanced);
    add(v.nvdec_emulation, Graphics, Advanced);
    add(v.aspect_ratio, Graphics, Advanced);
    add(v.game_dlss_network, Graphics, Advanced);
    add(v.post_shader_enabled, Graphics, Advanced);
    add(v.memory_layout_mode, Graphics, Advanced);
    add(v.cpu_accuracy, Graphics, Advanced);
    add(v.use_disk_shader_cache, Graphics, Advanced, true);
    add(v.use_vulkan_driver_pipeline_cache, Graphics, Advanced, true);
    add(v.use_graphics_pipeline_library, Graphics, Advanced, true);
    add(v.shader_warm_threads, Graphics, Advanced, true);
    // Graphics, expert: next to nothing visible, or for troubleshooting.
    for (Settings::BasicSetting* const setting : std::initializer_list<Settings::BasicSetting*>{
             &v.dma_accuracy, &v.gpu_fence_behavior, &v.native_compute_write_mark,
             &v.sync_memory_operations, &v.renderer_force_max_clock,
             &v.skip_cpu_inner_invalidation, &v.async_presentation, &v.gpu_unswizzle_enabled,
             &v.gpu_unswizzle_texture_size, &v.gpu_unswizzle_stream_size,
             &v.gpu_unswizzle_chunk_size, &v.enable_compute_pipelines, &v.use_video_framerate,
             &v.barrier_feedback_loops, &v.enable_buffer_history, &v.fix_bloom_effects,
             &v.frame_pacing_mode, &v.dyna_state, &v.vertex_input_dynamic_state,
             &v.mesh_shaders, &v.sample_shading, &v.cpu_clock, &v.gpu_clock, &v.cpu_ticks,
             &v.sync_core_speed, &v.speed_limit, &v.turbo_speed_limit, &v.slow_speed_limit,
             &v.use_multi_core, &v.cpu_backend, &v.cpuopt_unsafe_host_mmu,
             &v.cpuopt_unsafe_unfuse_fma, &v.cpuopt_unsafe_reduce_fp_error,
             &v.cpuopt_unsafe_ignore_standard_fpcr, &v.cpuopt_unsafe_inaccurate_nan,
             &v.cpuopt_unsafe_fastmem_check, &v.cpuopt_unsafe_ignore_global_monitor}) {
        add(*setting, Graphics, Expert);
    }
    // Audio, system, general: for every game.
    add(v.volume, Audio, Essential, true);
    add(v.audio_muted, Audio, Essential, true);
    add(ui.mute_when_in_background, Audio, Essential, true);
    add(v.sound_index, Audio, Essential, true);
    add(v.language_index, System, Essential, true);
    add(v.region_index, System, Essential, true);
    add(v.time_zone_index, System, Essential, true);
    add(ui.confirm_before_stopping, General, Essential, true);
    add(ui.pause_when_in_background, General, Essential, true);
    add(ui.hide_mouse, General, Essential, true);
    add(ui.select_user_on_boot, General, Essential, true);
    add(ui.check_for_updates, General, Essential, true);
    // Controls (2026-11-30): the options under the players.
    named(v.vibration_enabled, Controls, tr("Vibration"),
          tr("The controllers vibrate when the game asks for it."));
    named(v.motion_enabled, Controls, tr("Motion controls"),
          tr("The game reads the controllers' gyroscope (aiming, steering)."));
    named(v.controller_navigation, Controls, tr("Navigate Cervin with a controller"),
          tr("The controller moves through Cervin's menus when no game runs."));
    named(v.enable_joycon_driver, Controls, tr("Joy-Con driver"),
          tr("Cervin talks to Joy-Con itself: motion, vibration and battery work better."));
    named(v.enable_procon_driver, Controls, tr("Pro Controller driver"),
          tr("Cervin talks to the Pro Controller itself. Turn it off if yours misbehaves."));
    named(v.enable_raw_input, Controls, tr("Raw input for Xbox controllers"),
          tr("For old Xbox 360 controllers and some arcade sticks. Leave it off otherwise."));
    named(v.keyboard_enabled, Controls, tr("Emulated keyboard"),
          tr("Games that accept a keyboard get your PC keyboard."));
    named(v.mouse_enabled, Controls, tr("Emulated mouse"),
          tr("Games that accept a mouse get your PC mouse."));
    named(v.emulate_analog_keyboard, Controls, tr("Analog sticks from the keyboard"),
          tr("Keys mapped to a stick move it gradually instead of all at once."));
    named(v.enable_udp_controller, Controls, tr("Motion from a phone (UDP)"),
          tr("Motion from an app on your phone (cemuhook protocol)."));
    named(v.enable_ring_controller, Controls, tr("Ring-Con"),
          tr("For Ring Fit Adventure, with a Joy-Con in the Ring-Con."));
    named(v.enable_ir_sensor, Controls, tr("Infrared camera"),
          tr("The right Joy-Con's camera, for the few games that use it."));
    named(v.random_amiibo_id, Controls, tr("Random amiibo ID"),
          tr("Each amiibo scan looks like a new amiibo (for games that limit scans per day)."));
    named(v.debug_pad_enabled, Controls, tr("Debug controller"),
          tr("A developer's controller. Only for testing."));
    // Network.
    named(v.airplane_mode, Network, tr("Airplane mode"),
          tr("The emulated console has no network at all."));
    named(v.network_interface, Network, tr("Network interface"),
          tr("The network card the emulated console uses for local wireless play."));
    // Folders and games.
    named(ui.cache_game_list, Folders, tr("Remember the game list"),
          tr("The library shows at once at start-up, then checks the folders."));
    named(v.gamecard_inserted, Folders, tr("Game card inserted"),
          tr("The emulated console sees a game card in its slot."));
    named(v.gamecard_current_game, Folders, tr("The running game as the game card"),
          tr("The inserted game card is the game you start."));
    named(v.dump_exefs, Folders, tr("Dump the ExeFS"),
          tr("Copies the game's code files to the dump folder when it starts. For modders."));
    named(v.dump_nso, Folders, tr("Dump the NSO files"),
          tr("Copies the game's decrypted modules to the dump folder. For modders."));
    // Interface.
    named(ui.language, Interface, tr("Language"), tr("Cervin's language. Applied at once."));
    named(ui.show_play_time, Interface, tr("Show play time"),
          tr("The time played under each game."));
    named(ui.show_add_ons, Interface, tr("Show updates and DLC"),
          tr("The detailed list shows the updates and DLC each game has."));
    named(ui.show_size, Interface, tr("Show file sizes"), tr("In the detailed list."));
    named(ui.show_types, Interface, tr("Show file types"), tr("In the detailed list."));
    named(ui.enable_screenshot_save_as, Interface, tr("Ask where to save screenshots"),
          tr("Each screenshot asks for a name and a folder; otherwise it goes to the screenshots "
             "folder."));
    named(ui.screenshot_height, Interface, tr("Screenshot height"),
          tr("In pixels; 0 keeps the size the game is drawn at."));
    Rebuild();
}

QuickSettingsBridge::~QuickSettingsBridge() = default;

QQuickWidget* QuickSettingsBridge::MakeView(QWidget* parent) {
    auto* view = new QQuickWidget(parent);
    view->setResizeMode(QQuickWidget::SizeRootObjectToView);
    view->setClearColor(QColor(0x0e, 0x0e, 0x10));
    view->rootContext()->setContextProperty(QStringLiteral("settings"), this);
    view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/Cervin/UI/SettingsView.qml")));
    if (view->status() != QQuickWidget::Ready) {
        for (const QQmlError& error : view->errors()) {
            LOG_ERROR(Frontend, "Settings (Qt Quick): {}", error.toString().toStdString());
        }
        delete view;
        return nullptr;
    }
    return view;
}

QStringList QuickSettingsBridge::Categories() const {
    return {tr("Graphics"),   tr("Games"),   tr("Audio"),   tr("System and profiles"),
            tr("General"),    tr("Controls"), tr("Network"),
            tr("Folders and games"), tr("Interface"), tr("Shortcuts")};
}

QVariantList QuickSettingsBridge::Levels() const {
    if (category != Graphics) {
        return {};
    }
    int counts[3] = {0, 0, 0};
    for (const Entry& entry : entries) {
        if (entry.category == Graphics) {
            ++counts[entry.level];
        }
    }
    return {QVariantList{tr("Essentials"), counts[0]}, QVariantList{tr("Advanced"), counts[1]},
            QVariantList{tr("Expert"), counts[2]}};
}

bool QuickSettingsBridge::Running() const {
    // CERVIN_TEST_SETTINGS_OVERLAY shows them as over a running game.
    static const bool test = std::getenv("CERVIN_TEST_SETTINGS_OVERLAY") != nullptr;
    return test || (hooks.emulation_running && hooks.emulation_running());
}

bool QuickSettingsBridge::Classic() const {
    return false; // every page in Qt Quick since 2026-11-30
}

void QuickSettingsBridge::SetGames(std::vector<std::pair<QString, u64>> games_) {
    games = std::move(games_);
}

void QuickSettingsBridge::Reload() {
    ScanOverrides();
    Rebuild();
}

void QuickSettingsBridge::ScanOverrides() {
    overridden_in.assign(entries.size(), {});
    if (!hooks.with_game_settings || Running()) {
        return;
    }
    // Only the games that have a settings file: loading a game's settings creates one.
    const std::filesystem::path folder =
        Common::FS::GetEdenPath(Common::FS::EdenPath::ConfigDir) / "custom";
    for (const auto& [name, program_id] : games) {
        const auto file = folder / fmt::format("{:016X}.ini", program_id);
        std::error_code error;
        if (!std::filesystem::exists(file, error)) {
            continue;
        }
        hooks.with_game_settings(program_id, [&] {
            for (size_t i = 0; i < entries.size(); ++i) {
                const Entry& entry = entries[i];
                if (entry.category != Games && !entry.global_only &&
                    entry.setting->Switchable() && !entry.setting->UsingGlobal() &&
                    entry.setting->ToString() != entry.setting->ToStringGlobal()) {
                    overridden_in[i].push_back(program_id);
                }
            }
            return false;
        });
    }
}

void QuickSettingsBridge::SetPageGame(u64 program_id) {
    if (program_id != page_game) {
        tried.clear();
    }
    page_game = program_id;
    BuildGameSettings();
    BuildRecommendations();
    emit changed();
}

QStringList QuickSettingsBridge::GameThemes() const {
    return {tr("Picture"), tr("Smoothness"), tr("Stability and memory"), tr("Processor")};
}

int QuickSettingsBridge::GameDoor() const {
    return std::clamp(static_cast<int>(UISettings::values.game_settings_door.GetValue()), 0, 2);
}

void QuickSettingsBridge::SetGameDoor(int value) {
    UISettings::values.game_settings_door.SetValue(static_cast<u8>(std::clamp(value, 0, 2)));
    if (hooks.save) {
        hooks.save();
    }
    emit changed();
}

int QuickSettingsBridge::ThemeOf(const Settings::BasicSetting* setting) {
    const auto& v = Settings::values;
    const auto in = [setting](std::initializer_list<const Settings::BasicSetting*> list) {
        return std::find(list.begin(), list.end(), setting) != list.end();
    };
    if (in({&v.resolution_setup, &v.nvidia_dlss_quality, &v.nvidia_dlss_preset,
            &v.use_docked_mode, &v.anti_aliasing, &v.scaling_filter, &v.fsr_sharpening_slider,
            &v.max_anisotropy, &v.aspect_ratio, &v.game_dlss_network, &v.post_shader_enabled,
            &v.fix_bloom_effects, &v.sample_shading})) {
        return 0;
    }
    if (in({&v.vsync_mode, &v.frame_generation, &v.use_speed_limit, &v.gpu_accuracy,
            &v.use_asynchronous_shaders, &v.use_asynchronous_gpu_emulation,
            &v.use_reactive_flushing, &v.frame_pacing_mode, &v.async_presentation,
            &v.renderer_force_max_clock, &v.gpu_clock, &v.speed_limit, &v.turbo_speed_limit,
            &v.slow_speed_limit, &v.use_video_framerate})) {
        return 1;
    }
    if (in({&v.cpu_accuracy, &v.cpu_clock, &v.cpu_ticks, &v.sync_core_speed, &v.use_multi_core,
            &v.cpu_backend, &v.cpuopt_unsafe_host_mmu, &v.cpuopt_unsafe_unfuse_fma,
            &v.cpuopt_unsafe_reduce_fp_error, &v.cpuopt_unsafe_ignore_standard_fpcr,
            &v.cpuopt_unsafe_inaccurate_nan, &v.cpuopt_unsafe_fastmem_check,
            &v.cpuopt_unsafe_ignore_global_monitor})) {
        return 3;
    }
    return 2; // textures, video memory, synchronisation: what keeps a game from breaking
}

int QuickSettingsBridge::EntryOf(const Settings::BasicSetting* setting) const {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].setting == setting && entries[i].category != Games) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<QuickSettingsBridge::Symptom> QuickSettingsBridge::MakeSymptoms() const {
    auto& v = Settings::values;
    using Settings::AnisotropyMode;
    using Settings::AntiAliasing;
    using Settings::AstcRecompression;
    using Settings::CpuAccuracy;
    using Settings::GpuAccuracy;
    using Settings::NvidiaDlssQuality;
    using Settings::ResolutionSetup;
    using Settings::ScalingFilter;
    using Settings::VramUsageMode;
    using Settings::VSyncMode;
    using R = ResolutionSetup;
    const QString nothing = tr("Nothing you will notice");
    // Resolution, from the finest down and from the coarsest up.
    const std::vector<std::string> finer =
        Values({R::Res1_4X, R::Res1_2X, R::Res3_4X, R::Res1X, R::Res5_4X, R::Res3_2X, R::Res2X,
                R::Res3X, R::Res4X, R::Res5X, R::Res6X, R::Res7X, R::Res8X});
    const std::vector<std::string> coarser(finer.rbegin(), finer.rend());
    const std::vector<Step> sharper{
        {Value(R::Res2X), tr("A picture twice as fine"), tr("Much more work for the graphics card")},
        {Value(R::Res3X), tr("A picture three times as fine"),
         tr("Even more work: for a strong graphics card")},
        {Value(R::Res4X), tr("A picture four times as fine"),
         tr("A very heavy load: only the strongest graphics cards")},
    };
    // DLSS from a bigger picture: what makes a game look as in another emulator set to Quality
    // (owner 2026-12-06, Eglantine looked sharper with DLSS Quality).
    using Q = NvidiaDlssQuality;
    const Fix dlss_sharper{
        &v.nvidia_dlss_quality,
        Values({Q::UltraPerformance, Q::Performance, Q::Balanced, Q::Quality, Q::Native}),
        {{Value(Q::Balanced), tr("DLSS starts from a bigger picture: sharper (NVIDIA RTX card)"),
          tr("A few frames per second")},
         {Value(Q::Quality),
          tr("DLSS starts from two thirds of the picture: clearly sharper (NVIDIA RTX card)"),
          tr("Fewer frames per second")},
         {Value(Q::Native),
          tr("DLSS only smooths the full-size picture: the sharpest (NVIDIA RTX card)"),
          tr("As heavy as without DLSS")}}};
    const Fix ground{&v.max_anisotropy,
                     {},
                     {{Value(AnisotropyMode::X16), tr("Ground textures stay sharp in the distance"),
                       tr("Very little")}}};
    return {
        {tr("It stutters"), QStringLiteral("chart"),
         {{&v.use_asynchronous_shaders,
           {},
           {{"true", tr("Fewer jolts the first time an effect shows"),
             tr("An effect can show a moment late the first time")}}},
          {&v.vram_usage_mode,
           {},
           {{Value(VramUsageMode::Conservative),
             tr("Fewer stutters from running out of video memory"),
             tr("Textures can load again a little more often")}}}}},
        {tr("Not enough FPS"), QStringLiteral("chart"),
         {{&v.resolution_setup,
           coarser,
           {{Value(R::Res1X), tr("The size the game is made for: much less work for the graphics card"),
             tr("Less sharp if you were above 1X")},
            {Value(R::Res3_4X), tr("Almost half the pixels to draw: clearly more FPS"),
             tr("A softer picture")},
            {Value(R::Res1_2X), tr("A quarter of the pixels to draw: the most FPS"),
             tr("A clearly blurry picture")}}},
          {&v.gpu_accuracy,
           {},
           {{Value(GpuAccuracy::Low), tr("More frames per second"),
             tr("Rare small glitches in a few games")}}},
          {&v.nvidia_dlss_quality,
           Values({NvidiaDlssQuality::Native, NvidiaDlssQuality::Quality, NvidiaDlssQuality::Balanced,
                   NvidiaDlssQuality::Performance, NvidiaDlssQuality::UltraPerformance}),
           {{Value(NvidiaDlssQuality::Balanced),
             tr("DLSS starts from a slightly smaller picture: a few more FPS (NVIDIA RTX card)"),
             tr("Hardly softer")},
            {Value(NvidiaDlssQuality::Performance),
             tr("DLSS starts from a smaller picture: more FPS (NVIDIA RTX card)"),
             tr("A slightly softer picture")},
            {Value(NvidiaDlssQuality::UltraPerformance),
             tr("DLSS starts from a third of the picture: the most FPS (NVIDIA RTX card)"),
             tr("A clearly softer picture")}}},
          {&v.anti_aliasing,
           Values({AntiAliasing::Smaa, AntiAliasing::Fxaa, AntiAliasing::None}),
           {{Value(AntiAliasing::Fxaa), tr("Lighter edge smoothing: a few more FPS"),
             tr("Edges a little less smooth")},
            {Value(AntiAliasing::None), tr("No edge smoothing: a few more FPS"),
             tr("Jagged edges come back")}}}}},
        {tr("It's blurry"), QStringLiteral("eye"),
         {dlss_sharper,
          {&v.resolution_setup, finer, sharper},
          {&v.scaling_filter,
           {},
           {{Value(ScalingFilter::Fsr),
             tr("Sharper edges when the picture is enlarged to your screen"), nothing}}},
          ground}},
        {tr("The picture tears"), QStringLiteral("expand"),
         {{&v.vsync_mode,
           {},
           {{Value(VSyncMode::Fifo), tr("No more horizontal cut line"),
             tr("A little more delay between your button and the screen")}}}}},
        {tr("Crash or black screen"), QStringLiteral("wrench"),
         {{&v.vram_usage_mode,
           {},
           {{Value(VramUsageMode::Conservative), tr("Stays well under your card's video memory"),
             tr("Textures can load again a little more often")}}},
          {&v.astc_recompression,
           {},
           {{Value(AstcRecompression::Bc3), tr("Textures take up to four times less video memory"),
             tr("A very slight loss of detail")}}},
          {&v.cpu_accuracy,
           {},
           {{Value(CpuAccuracy::Auto), tr("Cervin picks the safe way for each part of the game"),
             nothing}}}}},
        {tr("Graphical glitches"), QStringLiteral("eye"),
         {{&v.gpu_accuracy,
           {},
           {{Value(GpuAccuracy::High), tr("Fewer wrong colours, shadows and effects"),
             tr("Fewer frames per second")}}},
          {&v.use_asynchronous_shaders,
           {},
           {{"false", tr("Effects never show late or wrong the first time"),
             tr("A jolt the first time an effect shows")}}}}},
        {tr("The game runs too fast"), QStringLiteral("restart"),
         {{&v.use_speed_limit, {}, {{"true", tr("The game keeps its normal speed"), nothing}}}}},
        {tr("I want it prettier"), QStringLiteral("spark"),
         {dlss_sharper,
          {&v.resolution_setup, finer, sharper},
          {&v.anti_aliasing,
           Values({AntiAliasing::None, AntiAliasing::Fxaa, AntiAliasing::Smaa}),
           {{Value(AntiAliasing::Smaa), tr("Smooth edges, no more jaggies"),
             tr("A few frames per second")}}},
          ground}},
    };
}

const QuickSettingsBridge::Step* QuickSettingsBridge::NextStep(const Fix& fix,
                                                               const std::string& current) {
    const auto rank = [&fix](const std::string& value) {
        if (fix.order.empty()) {
            for (size_t i = 0; i < fix.steps.size(); ++i) {
                if (fix.steps[i].value == value) {
                    return static_cast<int>(i);
                }
            }
            return -1;
        }
        const auto it = std::find(fix.order.begin(), fix.order.end(), value);
        return it == fix.order.end() ? -1 : static_cast<int>(it - fix.order.begin());
    };
    const int now = rank(current);
    for (const Step& step : fix.steps) {
        if (rank(step.value) > now) {
            return &step;
        }
    }
    return nullptr;
}

void QuickSettingsBridge::BuildGameSettings() {
    game_all.clear();
    game_symptoms.clear();
    game_duplicates.clear();
    game_own_count = 0;
    game_ready = false;
    if (page_game == 0 || !hooks.with_game_settings || Running()) {
        return;
    }
    // The values the game plays with, with its settings loaded.
    struct GameValue {
        bool own = false;
        std::string value;
        std::string global;
    };
    std::vector<GameValue> values(entries.size());
    hooks.with_game_settings(page_game, [&] {
        game_ready = true;
        for (size_t i = 0; i < entries.size(); ++i) {
            Settings::BasicSetting* const setting = entries[i].setting;
            const bool own = setting->Switchable() && !setting->UsingGlobal();
            values[i] = {own, own ? setting->ToString() : setting->ToStringGlobal(),
                         setting->ToStringGlobal()};
        }
        return false;
    });
    if (!game_ready) {
        return;
    }
    const auto per_game = [this](size_t i) {
        const Entry& entry = entries[i];
        return entry.category != Games && !entry.global_only && entry.setting->Switchable();
    };
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& entry = entries[i];
        Settings::BasicSetting* const setting = entry.setting;
        if (!per_game(i)) {
            continue;
        }
        const QString label = EntryLabel(entry);
        if (label.isEmpty()) {
            continue;
        }
        const auto& [own, value, global] = values[i];
        const QString description = EntryDescription(entry);
        const QString first = description.section(QChar(10), 0, 0).trimmed();
        QVariantMap row;
        row[QStringLiteral("entry")] = static_cast<int>(i);
        row[QStringLiteral("label")] = label;
        row[QStringLiteral("description")] = first;
        row[QStringLiteral("details")] =
            description.trimmed() != first ? description.trimmed() : QString{};
        row[QStringLiteral("theme")] = ThemeOf(setting);
        row[QStringLiteral("tier")] = entry.level;
        row[QStringLiteral("own")] = own && value != global;
        row[QStringLiteral("duplicate")] = own && value == global;
        row[QStringLiteral("globalText")] = ValueText(setting, global);
        row[QStringLiteral("valueText")] = ValueText(setting, value);
        row[QStringLiteral("enabled")] = true;
        QStringList choice_values;
        if (!FillControl(row, choice_values, setting, value)) {
            continue;
        }
        AddGuide(row, setting, value);
        if (own && value == global) {
            game_duplicates.append(row);
        } else if (own) {
            ++game_own_count;
        }
        game_all.append(row);
    }
    // The symptoms, each fix with the game's value and whether it is in place. A fix keeps its
    // index (tryFix) even when hidden: an empty label for a setting the game cannot have.
    symptoms = MakeSymptoms();
    for (const Symptom& symptom : symptoms) {
        QVariantList fixes;
        for (const Fix& fix : symptom.fixes) {
            QVariantMap row;
            const int index = EntryOf(fix.setting);
            if (index >= 0 && per_game(static_cast<size_t>(index))) {
                const GameValue& game_value = values[static_cast<size_t>(index)];
                const std::string& current = game_value.value;
                // The next step of the ladder; none: the game is already as far as it goes.
                const Step* const next = NextStep(fix, current);
                const auto tried_it = tried.find(fix.setting);
                row[QStringLiteral("label")] = EntryLabel(entries[static_cast<size_t>(index)]);
                row[QStringLiteral("yours")] = ValueText(fix.setting, current);
                row[QStringLiteral("proposed")] =
                    next ? ValueText(fix.setting, next->value) : QString{};
                if (next) {
                    row[QStringLiteral("gain")] = next->gain;
                    row[QStringLiteral("cost")] = next->cost;
                } else {
                    // At the end: what the value in place gives.
                    for (const Step& step : fix.steps) {
                        if (step.value == current) {
                            row[QStringLiteral("gain")] = step.gain;
                            row[QStringLiteral("cost")] = step.cost;
                        }
                    }
                }
                row[QStringLiteral("done")] = next == nullptr;
                row[QStringLiteral("ladder")] = fix.steps.size() > 1;
                row[QStringLiteral("undo")] = tried_it != tried.end();
                row[QStringLiteral("before")] =
                    tried_it != tried.end()
                        ? ValueText(fix.setting, tried_it->second.value_or(game_value.global))
                        : QString{};
            } else {
                row[QStringLiteral("label")] = QString{};
            }
            fixes.append(row);
        }
        game_symptoms.append(QVariantMap{{QStringLiteral("label"), symptom.label},
                                         {QStringLiteral("icon"), symptom.icon},
                                         {QStringLiteral("fixes"), fixes}});
    }
}

void QuickSettingsBridge::setGameValue(int entry, const QVariant& value) {
    if (entry < 0 || entry >= static_cast<int>(entries.size()) || page_game == 0) {
        return;
    }
    Settings::BasicSetting* const setting = entries[static_cast<size_t>(entry)].setting;
    QVariantMap probe;
    QStringList choice_values;
    FillControl(probe, choice_values, setting, setting->ToStringGlobal());
    const std::optional<std::string> text = TextFor(setting, choice_values, value);
    if (!text) {
        return;
    }
    // The global value: the game follows it again rather than keeping a copy of it.
    const bool global = *text == setting->ToStringGlobal();
    LOG_INFO(Frontend, "Settings: {} = {}{} ({:016X})", setting->GetLabel(), *text,
             global ? " (the global value)" : "", page_game);
    tried.erase(setting);
    Write(setting, *text, global, page_game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::resetGameValue(int entry) {
    if (entry < 0 || entry >= static_cast<int>(entries.size()) || page_game == 0) {
        return;
    }
    Settings::BasicSetting* const setting = entries[static_cast<size_t>(entry)].setting;
    LOG_INFO(Frontend, "Settings: {} follows the global value again ({:016X})",
             setting->GetLabel(), page_game);
    tried.erase(setting);
    Write(setting, {}, true, page_game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::cleanDuplicates() {
    if (page_game == 0 || !hooks.with_game_settings || Running()) {
        return;
    }
    std::vector<Settings::BasicSetting*> list;
    for (const QVariant& row : game_duplicates) {
        list.push_back(entries[static_cast<size_t>(row.toMap().value(QStringLiteral("entry")).toInt())].setting);
    }
    hooks.with_game_settings(page_game, [&] {
        for (Settings::BasicSetting* const setting : list) {
            setting->SetGlobal(true);
        }
        return true;
    });
    LOG_INFO(Frontend, "Settings: {} duplicate(s) cleaned ({:016X})", list.size(), page_game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::tryFix(int symptom, int fix) {
    if (symptom < 0 || symptom >= static_cast<int>(symptoms.size()) || page_game == 0 ||
        !hooks.with_game_settings || Running()) {
        return;
    }
    const std::vector<Fix>& fixes = symptoms[static_cast<size_t>(symptom)].fixes;
    if (fix < 0 || fix >= static_cast<int>(fixes.size())) {
        return;
    }
    const Fix& item = fixes[static_cast<size_t>(fix)];
    Settings::BasicSetting* const setting = item.setting;
    if (!setting->Switchable()) {
        return;
    }
    std::optional<std::string> before;
    std::string current;
    std::string global;
    hooks.with_game_settings(page_game, [&] {
        if (!setting->UsingGlobal()) {
            before = setting->ToString();
        }
        current = before.value_or(setting->ToStringGlobal());
        global = setting->ToStringGlobal();
        return false;
    });
    // One step further each time; Undo goes back to before the first one.
    const Step* const next = NextStep(item, current);
    if (!next) {
        return;
    }
    if (!tried.contains(setting)) {
        tried[setting] = before;
    }
    LOG_INFO(Frontend, "Settings: tried {} = {} for \"{}\" ({:016X})", setting->GetLabel(),
             next->value, symptoms[static_cast<size_t>(symptom)].label.toStdString(), page_game);
    Write(setting, next->value, next->value == global, page_game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::undoFix(int symptom, int fix) {
    if (symptom < 0 || symptom >= static_cast<int>(symptoms.size()) || page_game == 0) {
        return;
    }
    const std::vector<Fix>& fixes = symptoms[static_cast<size_t>(symptom)].fixes;
    if (fix < 0 || fix >= static_cast<int>(fixes.size())) {
        return;
    }
    Settings::BasicSetting* const setting = fixes[static_cast<size_t>(fix)].setting;
    const auto it = tried.find(setting);
    if (it == tried.end()) {
        return;
    }
    const std::optional<std::string> before = it->second;
    tried.erase(it);
    LOG_INFO(Frontend, "Settings: {} back to {} ({:016X})", setting->GetLabel(),
             before.value_or("the global value"), page_game);
    Write(setting, before.value_or(std::string{}), !before.has_value(), page_game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::pushToGames(int row) {
    if (row < 0 || row >= static_cast<int>(shown.size()) || !hooks.with_game_settings ||
        Running()) {
        return;
    }
    const size_t entry = static_cast<size_t>(shown[static_cast<size_t>(row)]);
    Settings::BasicSetting* const setting = entries[entry].setting;
    const std::vector<u64> list = overridden_in[entry];
    for (const u64 program_id : list) {
        hooks.with_game_settings(program_id, [&] {
            setting->SetGlobal(true);
            return true;
        });
    }
    LOG_INFO(Frontend, "Settings: {} now follows the global value in {} game(s)",
             setting->GetLabel(), list.size());
    ScanOverrides();
    Rebuild();
}

void QuickSettingsBridge::openGamePage(const QString& program_id) {
    const u64 id = program_id.toULongLong(nullptr, 16);
    // After the QML handler that called this has returned (see openClassic).
    QTimer::singleShot(0, this, [this, id] {
        if (hooks.open_game_page) {
            hooks.open_game_page(id);
        }
    });
}

void QuickSettingsBridge::SetCategory(int value) {
    category = std::clamp(value, 0, static_cast<int>(Shortcuts));
    search.clear();
    Rebuild();
}

void QuickSettingsBridge::SetLevel(int value) {
    level = std::clamp(value, 0, 2);
    Rebuild();
}

void QuickSettingsBridge::SetSearch(const QString& value) {
    search = value;
    Rebuild();
}

QString QuickSettingsBridge::ValueText(const Settings::BasicSetting* setting,
                                       const std::string& value) const {
    if (setting->IsEnum()) {
        if (const auto it = enumerations->find(setting->EnumIndex()); it != enumerations->end()) {
            const u32 number = static_cast<u32>(std::strtoul(value.c_str(), nullptr, 10));
            for (const auto& [item, text] : it->second) {
                if (item == number) {
                    return text;
                }
            }
        }
    }
    if (setting->TypeId() == typeid(bool).name() || value == "true" || value == "false") {
        return value == "true" ? tr("On") : tr("Off");
    }
    return QString::fromStdString(value);
}

QString QuickSettingsBridge::EntryLabel(const Entry& entry) const {
    if (!entry.label.isEmpty()) {
        return entry.label;
    }
    const auto translation = translations->find(entry.setting->Id());
    return translation != translations->end() ? Label(translation->second.first)
                                              : QString::fromStdString(entry.setting->GetLabel());
}

QString QuickSettingsBridge::EntryDescription(const Entry& entry) const {
    if (!entry.description.isEmpty()) {
        return entry.description;
    }
    const auto translation = translations->find(entry.setting->Id());
    return translation != translations->end() ? translation->second.second : QString{};
}

QString QuickSettingsBridge::GameName(u64 program_id) {
    if (program_id == OcarinaOfTime) {
        return QStringLiteral("The Legend of Zelda: Ocarina of Time");
    }
    if (program_id == Settings::MarioKartWorldProgramId) {
        return QStringLiteral("Mario Kart World");
    }
    return QStringLiteral("%1").arg(program_id, 16, 16, QLatin1Char('0')).toUpper();
}

bool QuickSettingsBridge::FillControl(QVariantMap& row, QStringList& choice_values,
                                      const Settings::BasicSetting* setting,
                                      const std::string& value) const {
    if (const auto [values, texts] = Choices(setting); !values.isEmpty()) {
        // A text setting with a list of its own (network interface, language).
        choice_values = values;
        row[QStringLiteral("kind")] = QStringLiteral("enum");
        row[QStringLiteral("options")] = texts;
        row[QStringLiteral("current")] =
            (std::max)(0, static_cast<int>(values.indexOf(QString::fromStdString(value))));
        return true;
    }
    if (setting->IsEnum()) {
        QStringList options;
        int current = 0;
        if (const auto it = enumerations->find(setting->EnumIndex()); it != enumerations->end()) {
            const u32 number = static_cast<u32>(std::strtoul(value.c_str(), nullptr, 10));
            for (size_t j = 0; j < it->second.size(); ++j) {
                options.append(it->second[j].second);
                if (it->second[j].first == number) {
                    current = static_cast<int>(j);
                }
            }
        }
        if (options.isEmpty()) {
            return false;
        }
        row[QStringLiteral("kind")] = QStringLiteral("enum");
        row[QStringLiteral("options")] = options;
        row[QStringLiteral("current")] = current;
        return true;
    }
    if (value == "true" || value == "false") {
        row[QStringLiteral("kind")] = QStringLiteral("bool");
        row[QStringLiteral("current")] = value == "true";
        return true;
    }
    if (setting->Ranged() && setting->IsIntegral()) {
        row[QStringLiteral("kind")] = QStringLiteral("range");
        row[QStringLiteral("current")] = std::atoi(value.c_str());
        row[QStringLiteral("min")] = std::atoi(setting->MinVal().c_str());
        row[QStringLiteral("max")] = std::atoi(setting->MaxVal().c_str());
        row[QStringLiteral("percent")] =
            (setting->Specialization() & Settings::Specialization::Percentage) != 0;
        return true;
    }
    if (setting->IsIntegral()) {
        row[QStringLiteral("kind")] = QStringLiteral("number");
        row[QStringLiteral("current")] = std::atoi(value.c_str());
        return true;
    }
    return false;
}

void QuickSettingsBridge::AddGuide(QVariantMap& row, const Settings::BasicSetting* setting,
                                   const std::string& value) const {
    const std::string key = setting->GetLabel();
    ConfigurationShared::SettingGuide guide;
    SettingDetails details;
    const bool has_guide = ConfigurationShared::FindGuide(key, guide);
    if (!FindDetails(key, details) && !has_guide) {
        return;
    }
    // setting_guide.cpp has the card texts of most settings; setting_details.cpp fills the
    // others and says what each choice does.
    const auto either = [](const QString& first, const QString& second) {
        return first.isEmpty() ? second : first;
    };
    QVariantMap out;
    out[QStringLiteral("what")] = either(guide.what, details.what);
    out[QStringLiteral("effect")] = either(guide.effect, details.effect);
    out[QStringLiteral("reco")] = either(guide.reco, details.reco);
    QVariantList chips;
    for (const auto& chip : guide.chips.empty() ? details.chips : guide.chips) {
        using ConfigurationShared::ChipKind;
        QVariantMap item;
        item[QStringLiteral("kind")] = chip.kind == ChipKind::Plus    ? QStringLiteral("plus")
                                       : chip.kind == ChipKind::Minus ? QStringLiteral("minus")
                                                                      : QStringLiteral("info");
        item[QStringLiteral("text")] = chip.text;
        chips.append(item);
    }
    out[QStringLiteral("chips")] = chips;

    // The choices in the control's order. Each text starts with the choice's name ("Mailbox: no
    // tearing..."): the panel shows the name apart, in bold.
    static const QRegularExpression name_prefix(QStringLiteral("^.{1,40}? ?: +"));
    QVariantList choices;
    // Also beside the control (owner 2026-12-06: the details are far from what you change):
    // the current choice's text under it, and each choice's text in the list ("choiceTexts",
    // in the list's order).
    QStringList choice_texts;
    QString current_text;
    const auto add_choice = [&](const QString& label, std::string_view saved) {
        QString body;
        for (const auto& [choice_value, text] : details.choices) {
            if (choice_value == saved) {
                body = text;
                body.remove(name_prefix);
                if (!body.isEmpty()) {
                    body[0] = body[0].toUpper();
                }
            }
        }
        choice_texts.append(body);
        if (value == saved) {
            current_text = body;
        }
        if (body.isEmpty()) {
            return;
        }
        QVariantMap choice;
        choice[QStringLiteral("label")] = label;
        choice[QStringLiteral("text")] = body;
        choice[QStringLiteral("current")] = value == saved;
        choices.append(choice);
    };
    if (setting->IsEnum()) {
        if (const auto it = enumerations->find(setting->EnumIndex()); it != enumerations->end()) {
            for (const auto& [number, name] : it->second) {
                add_choice(name, std::to_string(number));
            }
        }
    } else if (value == "true" || value == "false") {
        add_choice(tr("On"), "true");
        add_choice(tr("Off"), "false");
    }
    out[QStringLiteral("choices")] = choices;
    row[QStringLiteral("guide")] = out;
    if (setting->IsEnum()) {
        row[QStringLiteral("choiceTexts")] = choice_texts;
    }
    row[QStringLiteral("currentText")] = current_text;
}

std::optional<std::string> QuickSettingsBridge::TextFor(const Settings::BasicSetting* setting,
                                                        const QStringList& choices,
                                                        const QVariant& value) const {
    if (!choices.isEmpty()) {
        const int index = value.toInt();
        if (index < 0 || index >= choices.size()) {
            return std::nullopt;
        }
        return choices[index].toStdString();
    }
    if (setting->IsEnum()) {
        const auto it = enumerations->find(setting->EnumIndex());
        const int index = value.toInt();
        if (it == enumerations->end() || index < 0 ||
            index >= static_cast<int>(it->second.size())) {
            return std::nullopt;
        }
        return std::to_string(it->second[static_cast<size_t>(index)].first);
    }
    if (value.typeId() == QMetaType::Bool) {
        return value.toBool() ? "true" : "false";
    }
    return std::to_string(value.toInt());
}

QVariantList QuickSettingsBridge::GameOptions(u64 program_id) {
    option_entries.clear();
    option_values.clear();
    const bool running = Running();
    std::vector<std::pair<bool, std::string>> own(entries.size(), {false, {}});
    if (hooks.with_game_settings && !running) {
        hooks.with_game_settings(program_id, [&] {
            for (size_t i = 0; i < entries.size(); ++i) {
                Settings::BasicSetting* const setting = entries[i].setting;
                if (entries[i].game == program_id && setting->Switchable() &&
                    !setting->UsingGlobal()) {
                    own[i] = {true, setting->ToString()};
                }
            }
            return false;
        });
    }
    QVariantList list;
    QString last_group;
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& entry = entries[i];
        if (entry.category != Games || entry.game != program_id) {
            continue;
        }
        Settings::BasicSetting* const setting = entry.setting;
        const std::string value = own[i].first ? own[i].second
                                  : setting->Switchable() ? setting->ToStringGlobal()
                                                          : setting->ToString();
        const QString description = EntryDescription(entry);
        QVariantMap row;
        row[QStringLiteral("row")] = static_cast<int>(option_entries.size());
        row[QStringLiteral("label")] = EntryLabel(entry);
        const QString first = description.section(QChar(10), 0, 0).trimmed();
        row[QStringLiteral("description")] = first;
        row[QStringLiteral("details")] = description.trimmed() != first ? description.trimmed() : QString{};
        row[QStringLiteral("group")] = entry.group;
        row[QStringLiteral("groupStart")] = entry.group != last_group;
        row[QStringLiteral("enabled")] = !running || (setting->RuntimeModifiable() && !own[i].first);
        QStringList choice_values;
        if (!FillControl(row, choice_values, setting, value)) {
            continue;
        }
        AddGuide(row, setting, value);
        last_group = entry.group;
        list.append(row);
        option_entries.push_back(static_cast<int>(i));
        option_values.push_back(choice_values);
    }
    return list;
}

void QuickSettingsBridge::SetGameOption(u64 program_id, int row, const QVariant& value) {
    if (row < 0 || row >= static_cast<int>(option_entries.size())) {
        return;
    }
    Settings::BasicSetting* const setting = entries[static_cast<size_t>(option_entries[row])].setting;
    const std::optional<std::string> text =
        TextFor(setting, option_values[static_cast<size_t>(row)], value);
    if (!text) {
        return;
    }
    // The game's own value when it has one (set from its scope in Settings), else the global
    // one: the page and Settings > Games then always agree.
    bool own = false;
    if (setting->Switchable() && hooks.with_game_settings && !Running()) {
        hooks.with_game_settings(program_id, [&] {
            own = !setting->UsingGlobal();
            if (own) {
                setting->LoadString(*text);
            }
            return own;
        });
    }
    LOG_INFO(Frontend, "Settings: {} = {} (from the game's page{})", setting->GetLabel(), *text,
             own ? ", this game" : "");
    if (!own) {
        Settings::SetConfiguringGlobal(true);
        setting->LoadString(*text);
        if (hooks.save) {
            hooks.save();
        }
    }
    Rebuild();
}

void QuickSettingsBridge::Rebuild() {
    // Settings sets the global values only (owner 2026-12-06): a game's own values are on its
    // page. Each row says which games have a value of their own (ScanOverrides).
    const bool running = Running();
    const QString query = search.trimmed();
    if (overridden_in.size() != entries.size()) {
        overridden_in.assign(entries.size(), {});
    }

    rows.clear();
    shown.clear();
    row_values.clear();
    QString last_section;
    QString last_group;
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& entry = entries[i];
        Settings::BasicSetting* const setting = entry.setting;
        const bool game_option = entry.category == Games && entry.game != 0;
        const QString label = EntryLabel(entry);
        const QString description = EntryDescription(entry);
        if (label.isEmpty()) {
            continue;
        }
        if (!query.isEmpty()) {
            if (!label.contains(query, Qt::CaseInsensitive) &&
                !description.contains(query, Qt::CaseInsensitive)) {
                continue;
            }
        } else if (entry.category != category || (category == Graphics && entry.level != level)) {
            continue;
        }

        const std::string value =
            setting->Switchable() ? setting->ToStringGlobal() : setting->ToString();
        QVariantMap row;
        row[QStringLiteral("row")] = static_cast<int>(shown.size());
        row[QStringLiteral("label")] = label;
        // The first line under the name; all of it when the mouse rests on it.
        const QString first = description.section(QChar(10), 0, 0).trimmed();
        row[QStringLiteral("description")] = first;
        row[QStringLiteral("details")] = description.trimmed() != first ? description.trimmed() : QString{};
        row[QStringLiteral("enabled")] = !running || setting->RuntimeModifiable();
        // The games with a value of their own: {name, id} (the chip opens their page).
        QVariantList games_list;
        for (const u64 id : overridden_in[i]) {
            QString name = GameName(id);
            for (const auto& [title, program_id] : games) {
                if (program_id == id) {
                    name = title;
                }
            }
            games_list.append(QVariantMap{
                {QStringLiteral("name"), name},
                {QStringLiteral("id"), QStringLiteral("%1").arg(id, 16, 16, QLatin1Char('0'))}});
        }
        row[QStringLiteral("overrideGames")] = games_list;
        // Headings: the game, then the part of its options.
        const QString section = game_option ? GameName(entry.game) : QString{};
        const QString group = game_option ? entry.group : QString{};
        row[QStringLiteral("section")] = section;
        row[QStringLiteral("group")] = group;
        row[QStringLiteral("sectionStart")] = !section.isEmpty() && section != last_section;
        row[QStringLiteral("groupStart")] =
            !group.isEmpty() && (group != last_group || section != last_section);
        QStringList choice_values;
        if (!FillControl(row, choice_values, setting, value)) {
            continue; // text and device lists stay in the classic dialog
        }
        AddGuide(row, setting, value);
        last_section = section;
        last_group = group;
        rows.append(row);
        shown.push_back(static_cast<int>(i));
        row_values.push_back(choice_values);
    }

    // The preset the global values match (graphics essentials).
    using namespace Settings;
    const auto matches = [](ResolutionSetup r, NvidiaDlssQuality d, AntiAliasing a) {
        return values.resolution_setup.GetValue(true) == r &&
               values.nvidia_dlss_quality.GetValue(true) == d &&
               values.anti_aliasing.GetValue(true) == a;
    };
    preset = matches(ResolutionSetup::Res2X, NvidiaDlssQuality::Quality, AntiAliasing::Smaa)  ? 0
             : matches(ResolutionSetup::Res1X, NvidiaDlssQuality::Balanced, AntiAliasing::Fxaa) ? 1
             : matches(ResolutionSetup::Res1X, NvidiaDlssQuality::Performance,
                       AntiAliasing::None)                                                      ? 2
                                                                                                : 3;
    BuildRecommendations();
    BuildExtra();
    emit changed();
}

void QuickSettingsBridge::BuildRecommendations() {
    const u64 game = page_game;
    std::vector<Recommendation> list;
    auto& v = Settings::values;
    using namespace Settings;
    const QString card = QString::fromStdString(v.vulkan_device_name.GetValue(true));
    const bool nvidia_rtx = card.contains(QStringLiteral("RTX"), Qt::CaseInsensitive);
    const bool amd = card.contains(QStringLiteral("AMD"), Qt::CaseInsensitive) ||
                     card.contains(QStringLiteral("Radeon"), Qt::CaseInsensitive);
    if (game == MarioKartWorldProgramId) {
        // Reviewed 2026-12-06 from the owner's tests (Lakitu hunt, then the lag logs of v1.1.19):
        // GPU clocks on Normal made the game's dynamic resolution churn (7 s of image creation
        // in 7 minutes), Overclock plus forced maximum clocks cut the hitches from 49 to 16 a
        // minute; CPU "Accurate" brought nothing. Handheld mode is no longer pushed: those tests
        // ran in TV mode, smooth at 30 FPS. Kept in step with
        // Settings::SetMarioKartWorldRecommendedSettings (written once, never imposed at start).
        reco_title = tr("Recommended settings for Mario Kart World");
        list = {
            {&v.resolution_setup, Value(ResolutionSetup::Res1X), tr("The size the game is made for")},
            {&v.gpu_accuracy, Value(GpuAccuracy::Low), tr("Faster, tested on this game")},
            {&v.gpu_clock, Value(GpuClock::Overclock), tr("The game's dynamic resolution stops churning")},
            {&v.renderer_force_max_clock, "true", tr("Less waiting when the game reads the graphics card")},
            {&v.cpu_accuracy, Value(CpuAccuracy::Auto), tr("Accurate is slower and fixes nothing here")},
            {&v.use_asynchronous_shaders, "true", tr("Fewer stutters the first time")},
            {&v.astc_recompression, Value(AstcRecompression::Bc3), tr("The game fills video memory fast")},
            {&v.vram_usage_mode, Value(VramUsageMode::Conservative), tr("Avoids running out of memory in a race")},
            {&v.use_reactive_flushing, "false", tr("Less waiting for the processor")},
            {&v.vsync_mode, Value(VSyncMode::FifoRelaxed), tr("No tearing, little delay")},
            {&v.scaling_filter, Value(ScalingFilter::ScaleForce), tr("More natural upscaling")},
            {&v.anti_aliasing, Value(AntiAliasing::Fxaa), tr("Softer edges, cheap")},
        };
    } else if (game == OcarinaOfTime) {
        // New (owner 2026-11-30): OoT had none.
        reco_title = tr("Recommended settings for Ocarina of Time");
        list.push_back({&v.use_asynchronous_shaders, "true", tr("Fewer stutters the first time")});
        if (nvidia_rtx) {
            list.push_back({&v.nvidia_dlss_quality, Value(NvidiaDlssQuality::Quality),
                            tr("DLSS on your RTX card: sharp and fast")});
        } else {
            list.push_back({&v.oot_anti_aliasing, Value(OotAntiAliasing::Fsr3),
                            tr("FSR 3.1 works on every card")});
        }
        if (amd) {
            list.push_back({&v.occlusion_speedup, Value(OcclusionSpeedup::Full),
                            tr("Faster on AMD Radeon cards")});
        }
    } else {
        reco_title.clear();
    }
    // Keep the player's ticks while the list stays the same.
    if (list.size() == recommendations.size()) {
        for (size_t i = 0; i < list.size(); ++i) {
            if (list[i].setting == recommendations[i].setting) {
                list[i].picked = recommendations[i].picked;
            }
        }
    }
    recommendations = std::move(list);

    // The values the game plays with now.
    std::vector<std::string> current(recommendations.size());
    if (game != 0 && hooks.with_game_settings && !Running()) {
        hooks.with_game_settings(game, [&] {
            for (size_t i = 0; i < recommendations.size(); ++i) {
                current[i] = recommendations[i].setting->ToString();
            }
            return false;
        });
    }
    reco.clear();
    for (size_t i = 0; i < recommendations.size(); ++i) {
        const Recommendation& item = recommendations[i];
        const auto translation = translations->find(item.setting->Id());
        QVariantMap row;
        row[QStringLiteral("label")] =
            item.setting == &v.cpu_accuracy ? tr("CPU accuracy") // "Accuracy" alone is unclear here
            : translation != translations->end() ? Label(translation->second.first)
                                                 : QString::fromStdString(item.setting->GetLabel());
        row[QStringLiteral("yours")] = ValueText(item.setting, current[i]);
        row[QStringLiteral("recommended")] = ValueText(item.setting, item.value);
        row[QStringLiteral("why")] = item.why;
        row[QStringLiteral("picked")] = item.picked;
        row[QStringLiteral("same")] = current[i] == item.value;
        reco.append(row);
    }
}

void QuickSettingsBridge::Write(Settings::BasicSetting* setting, const std::string& value,
                                bool reset, u64 game) {
    if (game != 0 && setting->Switchable()) {
        if (!hooks.with_game_settings || Running()) {
            return;
        }
        hooks.with_game_settings(game, [&] {
            if (reset) {
                setting->SetGlobal(true);
            } else {
                setting->SetGlobal(false);
                setting->LoadString(value);
            }
            return true;
        });
        return;
    }
    if (reset) {
        return;
    }
    Settings::SetConfiguringGlobal(true);
    setting->LoadString(value);
    if (hooks.save) {
        hooks.save();
    }
}

void QuickSettingsBridge::setValue(int row, const QVariant& value) {
    if (row < 0 || row >= static_cast<int>(shown.size())) {
        return;
    }
    Settings::BasicSetting* const setting = entries[static_cast<size_t>(shown[row])].setting;
    const std::optional<std::string> converted =
        TextFor(setting, row_values[static_cast<size_t>(row)], value);
    if (!converted) {
        return;
    }
    const std::string& text = *converted;
    LOG_INFO(Frontend, "Settings: {} = {}", setting->GetLabel(), text);
    Write(setting, text, false);
    if (setting == &UISettings::values.language && hooks.language_changed) {
        hooks.language_changed(QString::fromStdString(text));
    }
    Rebuild();
}

void QuickSettingsBridge::resetToGlobal(int row) {
    if (row < 0 || row >= static_cast<int>(shown.size())) {
        return;
    }
    Write(entries[static_cast<size_t>(shown[row])].setting, {}, true);
    Rebuild();
}

void QuickSettingsBridge::applyPreset(int index) {
    if (index < 0 || index > 2 || Running()) {
        return;
    }
    using namespace Settings;
    static constexpr std::array<std::tuple<ResolutionSetup, NvidiaDlssQuality, AntiAliasing>, 3>
        presets{{{ResolutionSetup::Res2X, NvidiaDlssQuality::Quality, AntiAliasing::Smaa},
                 {ResolutionSetup::Res1X, NvidiaDlssQuality::Balanced, AntiAliasing::Fxaa},
                 {ResolutionSetup::Res1X, NvidiaDlssQuality::Performance, AntiAliasing::None}}};
    const auto& [resolution, dlss, aa] = presets[static_cast<size_t>(index)];
    SetConfiguringGlobal(true);
    values.resolution_setup.SetValue(resolution);
    values.nvidia_dlss_quality.SetValue(dlss);
    values.anti_aliasing.SetValue(aa);
    LOG_INFO(Frontend, "Settings: graphics preset {} applied", index);
    if (hooks.save) {
        hooks.save();
    }
    Rebuild();
}

void QuickSettingsBridge::togglePick(int index) {
    if (index >= 0 && index < static_cast<int>(recommendations.size())) {
        recommendations[static_cast<size_t>(index)].picked =
            !recommendations[static_cast<size_t>(index)].picked;
        BuildRecommendations();
        emit changed();
    }
}

void QuickSettingsBridge::pickNone() {
    for (Recommendation& item : recommendations) {
        item.picked = false;
    }
    BuildRecommendations();
    emit changed();
}

void QuickSettingsBridge::applyRecommended() {
    const u64 game = page_game;
    if (game == 0 || !hooks.with_game_settings || Running()) {
        return;
    }
    int applied = 0;
    hooks.with_game_settings(game, [&] {
        for (const Recommendation& item : recommendations) {
            if (item.picked) {
                item.setting->SetGlobal(false);
                item.setting->LoadString(item.value);
                ++applied;
            }
        }
        // Written once into the game's settings, never applied again at each start (owner
        // 2026-12-06: "il ne faut pas l'imposer"): the player can change any of them after.
        return true;
    });
    LOG_INFO(Frontend, "Settings: {} recommended settings applied to {:016X}", applied, game);
    SetPageGame(page_game);
}

void QuickSettingsBridge::openClassic() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.open_classic) {
            hooks.open_classic();
        }
    });
}

void QuickSettingsBridge::goBack() {
    // Cervin: after the QML handler that called this has returned (a menu or dialog opened
    // here runs its own event loop, and a view item deleted meanwhile, with its handler still
    // running, makes Qt abort: the Mario Kart crash of 2026-11-30).
    QTimer::singleShot(0, this, [=, this] {
        if (hooks.back) {
            hooks.back();
        }
    });
}

} // namespace FritchiiUi
