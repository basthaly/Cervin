// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "common/settings.h"

namespace Settings {

inline constexpr u64 MarioKartWorldProgramId = 0x0400C3F00006E000ULL;

inline void SetMarioKartWorldRecommendedSettings(Values& settings, bool global) {
    const auto session = [global](auto& setting, auto value) {
        setting.SetGlobal(global);
        setting.SetValue(value);
    };
    session(settings.renderer_backend, RendererBackend::Vulkan);
    session(settings.resolution_setup, ResolutionSetup::Res1X);
    session(settings.gpu_accuracy, GpuAccuracy::Low);
    session(settings.use_asynchronous_shaders, true);
    session(settings.astc_recompression, AstcRecompression::Bc3);
    session(settings.vram_usage_mode, VramUsageMode::Conservative);
    session(settings.use_reactive_flushing, false);
    session(settings.vsync_mode, VSyncMode::FifoRelaxed);
    session(settings.scaling_filter, ScalingFilter::ScaleForce);
    session(settings.anti_aliasing, AntiAliasing::Fxaa);
    // Owner's lag logs, 2026-12-05/06 (v1.1.19): GPU clocks on Normal made the game's dynamic
    // resolution churn and recreate its images; Overclock with the GPU kept at its maximum clock
    // cut the hitches from 49 to 16 a minute. CPU "Accurate" brought nothing in that test.
    // Handheld mode is no longer forced: those tests ran in TV mode, smooth at 30 FPS.
    session(settings.gpu_clock, GpuClock::Overclock);
    session(settings.renderer_force_max_clock, true);
    session(settings.cpu_accuracy, CpuAccuracy::Auto);
}

inline bool ApplyMarioKartWorldPreset(Values& settings, u64 program_id, bool accepted) {
    if (!accepted || program_id != MarioKartWorldProgramId) {
        return false;
    }
    SetMarioKartWorldRecommendedSettings(settings, false);
    return true;
}

} // namespace Settings
