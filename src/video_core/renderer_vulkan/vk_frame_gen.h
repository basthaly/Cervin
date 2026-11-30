// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <mutex>

#include "common/common_types.h"
#include "video_core/renderer_vulkan/vk_present_manager.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"

namespace Vulkan {

class Device;
class MemoryAllocator;

/// Cervin (owner 2026-11-30, "Mode tous jeux"): frame generation for every game, without the
/// game's help. The present thread hands it each new frame; it keeps the previous one, estimates
/// how the picture moved between the two (block matching on brightness images at 1/8 and 1/4 of
/// the size, then a vector median), and draws the frame halfway (fg_interp.comp: each pixel
/// follows the motion or stays still, whichever matches better, so the HUD stays sharp).
/// The generated frame is shown halfway between the two game frames.
class FrameGen {
public:
    FrameGen(const Device& device, MemoryAllocator& allocator, const vk::CommandPool& command_pool);
    ~FrameGen();

    /// Whether frames should be generated now: the setting, a game slower than half the
    /// display's refresh rate (60 fps on 120 Hz, 30 fps on 60 Hz), and not paused or loading.
    /// measured_interval_ns: the time between the last game frames, used when the game's own
    /// frame period is unknown.
    [[nodiscard]] static bool Wanted(long long measured_interval_ns);

    /// Submits the work for `frame` (waits on its render_ready, which is then used up): saves it
    /// as the previous frame and, when `generate` and a previous frame of the same size exists,
    /// draws the in-between frame into Output(). Returns whether it drew one; Output()'s
    /// render_ready is then signalled when it is ready.
    bool Submit(Frame& frame, VkFormat image_format, bool generate, std::mutex& submit_mutex);

    /// The generated frame, to present like a game frame (its image is in the GENERAL layout).
    [[nodiscard]] Frame& Output() { return output; }

    /// Forgets the previous frame (the setting was turned off, the game stopped).
    void Reset() { has_previous = false; }

private:
    void Resize(u32 width, u32 height, VkFormat image_format);
    void UpdateSets(const Frame& frame);

    const Device& device;
    MemoryAllocator& allocator;

    vk::Sampler linear;
    vk::DescriptorSetLayout set_layout;
    vk::PipelineLayout pipeline_layout;
    vk::ShaderModule luma_shader, search_shader, smooth_shader, interp_shader;
    vk::Pipeline luma_pipeline, search_pipeline, smooth_pipeline, interp_pipeline;
    vk::DescriptorPool pool;
    vk::DescriptorSets sets;
    vk::CommandBuffer cmdbuf;
    vk::Fence done;

    u32 width = 0;
    u32 height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool has_previous = false;
    bool fresh = true; ///< the images are new: still in the UNDEFINED layout

    vk::Image previous;
    vk::ImageView previous_view;
    struct Plane {
        vk::Image image;
        vk::ImageView view;
        u32 width = 0;
        u32 height = 0;
    };
    // Brightness at 1/4 and 1/8 (previous, current), the fields (coarse, fine raw, fine).
    Plane quarter_previous, quarter_current, eighth_previous, eighth_current;
    Plane coarse_field, raw_field, fine_field;
    Frame output{};
};

} // namespace Vulkan
