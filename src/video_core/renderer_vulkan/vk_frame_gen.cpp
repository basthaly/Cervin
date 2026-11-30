// SPDX-License-Identifier: GPL-3.0-or-later

#include "video_core/renderer_vulkan/vk_frame_gen.h"

#include <algorithm>
#include <mutex>
#include <vector>

#include "common/logging.h"
#include "common/settings.h"
#include "video_core/host_shaders/fg_interp_comp_spv.h"
#include "video_core/host_shaders/fg_luma_comp_spv.h"
#include "video_core/host_shaders/fg_search_comp_spv.h"
#include "video_core/host_shaders/fg_smooth_comp_spv.h"
#include "video_core/nx2_perf.h"
#include "video_core/renderer_vulkan/vk_shader_util.h"
#include "video_core/vulkan_common/vulkan_device.h"
#include "video_core/vulkan_common/vulkan_memory_allocator.h"

namespace Vulkan {
namespace {

enum Set : u32 {
    LumaPrevious,
    LumaCurrent,
    EighthPrevious,
    EighthCurrent,
    SearchCoarse,
    SearchFine,
    Smooth,
    Interp,
    SetCount,
};

struct Parameters {
    s32 radius;
    s32 flag; // fg_luma: from_color; fg_search: use_guess
};

constexpr VkImageSubresourceRange COLOR_RANGE{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
constexpr u32 GROUP = 8;

u32 Groups(u32 size) {
    return (size + GROUP - 1) / GROUP;
}

vk::Image MakeImage(MemoryAllocator& allocator, u32 width, u32 height, VkFormat format,
                    VkImageUsageFlags usage) {
    return allocator.CreateImage({
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .imageType = VK_IMAGE_TYPE_2D,
        .format = format,
        .extent = {width, height, 1},
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = usage,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .queueFamilyIndexCount = 0,
        .pQueueFamilyIndices = nullptr,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
    });
}

vk::ImageView MakeView(const Device& device, VkImage image, VkFormat format) {
    return device.GetLogical().CreateImageView({
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .image = image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .components = {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
                       VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY},
        .subresourceRange = COLOR_RANGE,
    });
}

vk::Pipeline MakePipeline(const Device& device, VkPipelineLayout layout,
                          const vk::ShaderModule& shader) {
    return device.GetLogical().CreateComputePipeline({
        .sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .stage =
            {
                .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                .pNext = nullptr,
                .flags = 0,
                .stage = VK_SHADER_STAGE_COMPUTE_BIT,
                .module = *shader,
                .pName = "main",
                .pSpecializationInfo = nullptr,
            },
        .layout = layout,
        .basePipelineHandle = VK_NULL_HANDLE,
        .basePipelineIndex = 0,
    });
}

void ComputeToCompute(const vk::CommandBuffer& cmdbuf) {
    const VkMemoryBarrier barrier{
        .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .pNext = nullptr,
        .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
    };
    cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, barrier, {}, {});
}

VkImageMemoryBarrier General(VkImage image, VkAccessFlags src, VkAccessFlags dst,
                             VkImageLayout old_layout = VK_IMAGE_LAYOUT_GENERAL) {
    return VkImageMemoryBarrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .pNext = nullptr,
        .srcAccessMask = src,
        .dstAccessMask = dst,
        .oldLayout = old_layout,
        .newLayout = VK_IMAGE_LAYOUT_GENERAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = COLOR_RANGE,
    };
}

} // namespace

FrameGen::FrameGen(const Device& device_, MemoryAllocator& allocator_,
                   const vk::CommandPool& command_pool)
    : device{device_}, allocator{allocator_} {
    const auto& dld = device.GetLogical();
    linear = dld.CreateSampler({
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .magFilter = VK_FILTER_LINEAR,
        .minFilter = VK_FILTER_LINEAR,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .mipLodBias = 0.0f,
        .anisotropyEnable = VK_FALSE,
        .maxAnisotropy = 1.0f,
        .compareEnable = VK_FALSE,
        .compareOp = VK_COMPARE_OP_NEVER,
        .minLod = 0.0f,
        .maxLod = 0.0f,
        .borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK,
        .unnormalizedCoordinates = VK_FALSE,
    });
    // Every pass: three sampled images (0-2) and the image it writes (3).
    const std::array<VkDescriptorSetLayoutBinding, 4> bindings{{
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
    }};
    set_layout = dld.CreateDescriptorSetLayout({
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .bindingCount = static_cast<u32>(bindings.size()),
        .pBindings = bindings.data(),
    });
    const VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Parameters)};
    const VkDescriptorSetLayout layout_handle = *set_layout;
    pipeline_layout = dld.CreatePipelineLayout({
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .setLayoutCount = 1,
        .pSetLayouts = &layout_handle,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push,
    });
    luma_shader = BuildShader(device, FG_LUMA_COMP_SPV);
    search_shader = BuildShader(device, FG_SEARCH_COMP_SPV);
    smooth_shader = BuildShader(device, FG_SMOOTH_COMP_SPV);
    interp_shader = BuildShader(device, FG_INTERP_COMP_SPV);
    luma_pipeline = MakePipeline(device, *pipeline_layout, luma_shader);
    search_pipeline = MakePipeline(device, *pipeline_layout, search_shader);
    smooth_pipeline = MakePipeline(device, *pipeline_layout, smooth_shader);
    interp_pipeline = MakePipeline(device, *pipeline_layout, interp_shader);

    const std::array<VkDescriptorPoolSize, 2> sizes{{
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, SetCount * 3},
        {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, SetCount},
    }};
    pool = dld.CreateDescriptorPool({
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
        .maxSets = SetCount,
        .poolSizeCount = static_cast<u32>(sizes.size()),
        .pPoolSizes = sizes.data(),
    });
    std::array<VkDescriptorSetLayout, SetCount> layouts;
    layouts.fill(*set_layout);
    sets = pool.Allocate({
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .pNext = nullptr,
        .descriptorPool = *pool,
        .descriptorSetCount = SetCount,
        .pSetLayouts = layouts.data(),
    });

    auto buffers = command_pool.Allocate(2);
    cmdbuf = vk::CommandBuffer{buffers[0], device.GetDispatchLoader()};
    output.cmdbuf = vk::CommandBuffer{buffers[1], device.GetDispatchLoader()};
    done = dld.CreateFence({
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
    });
    output.render_ready = dld.CreateSemaphore({
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
        .pNext = nullptr,
        .flags = 0,
    });
    output.present_done = dld.CreateFence({
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
        .pNext = nullptr,
        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
    });
    LOG_INFO(Render_Vulkan, "Frame generation (all games) ready");
}

FrameGen::~FrameGen() {
    // Nothing of ours may still run on the GPU.
    done.Wait();
    output.present_done.Wait();
}

bool FrameGen::Wanted(long long measured_interval_ns) {
    if (!(Settings::values.frame_generation.GetValue() == Settings::FrameGeneration::Cervin)) {
        return false;
    }
    long long guest = VideoCommon::Nx2Perf::g_guest_frame_interval_ns.load(std::memory_order_relaxed);
    if (guest <= 0) {
        guest = measured_interval_ns;
    }
    // Paused, loading, or a slideshow: nothing to smooth. Whether the display has a refresh to
    // spare for a made-up frame is the present thread's call (vk_present_manager.cpp).
    return guest > 0 && guest <= 70'000'000;
}
void FrameGen::Resize(u32 width_, u32 height_, VkFormat image_format) {
    width = width_;
    height = height_;
    format = image_format;
    has_previous = false;
    fresh = true;
    previous = MakeImage(allocator, width, height, format,
                         VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    previous_view = MakeView(device, *previous, format);
    const auto plane = [this](Plane& p, u32 w, u32 h, VkFormat f) {
        p.width = std::max(w, 1u);
        p.height = std::max(h, 1u);
        p.image = MakeImage(allocator, p.width, p.height, f,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
        p.view = MakeView(device, *p.image, f);
    };
    const u32 qw = (width + 3) / 4;
    const u32 qh = (height + 3) / 4;
    const u32 ew = (qw + 1) / 2;
    const u32 eh = (qh + 1) / 2;
    plane(quarter_previous, qw, qh, VK_FORMAT_R16_SFLOAT);
    plane(quarter_current, qw, qh, VK_FORMAT_R16_SFLOAT);
    plane(eighth_previous, ew, eh, VK_FORMAT_R16_SFLOAT);
    plane(eighth_current, ew, eh, VK_FORMAT_R16_SFLOAT);
    plane(coarse_field, Groups(ew), Groups(eh), VK_FORMAT_R16G16_SFLOAT);
    plane(raw_field, Groups(qw), Groups(qh), VK_FORMAT_R16G16_SFLOAT);
    plane(fine_field, Groups(qw), Groups(qh), VK_FORMAT_R16G16_SFLOAT);

    output.width = width;
    output.height = height;
    output.image = MakeImage(allocator, width, height, VK_FORMAT_R8G8B8A8_UNORM,
                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    output.image_view = MakeView(device, *output.image, VK_FORMAT_R8G8B8A8_UNORM);
    LOG_INFO(Render_Vulkan, "Frame generation: {}x{} frames, motion field {}x{}", width, height,
             fine_field.width, fine_field.height);
}

void FrameGen::UpdateSets(const Frame& frame) {
    const VkImageView current = *frame.image_view;
    const VkImageView prev = *previous_view;
    struct Pass {
        VkImageView in0, in1, in2, out;
    };
    // Unused inputs repeat a valid one.
    const std::array<Pass, SetCount> passes{{
        {prev, prev, prev, *quarter_previous.view},
        {current, current, current, *quarter_current.view},
        {*quarter_previous.view, *quarter_previous.view, *quarter_previous.view,
         *eighth_previous.view},
        {*quarter_current.view, *quarter_current.view, *quarter_current.view,
         *eighth_current.view},
        {*eighth_current.view, *eighth_previous.view, *eighth_previous.view, *coarse_field.view},
        {*quarter_current.view, *quarter_previous.view, *coarse_field.view, *raw_field.view},
        {*raw_field.view, *raw_field.view, *raw_field.view, *fine_field.view},
        {prev, current, *fine_field.view, *output.image_view},
    }};
    std::array<VkDescriptorImageInfo, SetCount * 4> infos{};
    std::array<VkWriteDescriptorSet, SetCount * 4> writes{};
    for (u32 set = 0; set < SetCount; ++set) {
        const Pass& pass = passes[set];
        const std::array<VkImageView, 4> views{pass.in0, pass.in1, pass.in2, pass.out};
        for (u32 binding = 0; binding < 4; ++binding) {
            const u32 i = set * 4 + binding;
            const bool storage = binding == 3;
            infos[i] = VkDescriptorImageInfo{
                .sampler = storage ? VK_NULL_HANDLE : *linear,
                .imageView = views[binding],
                .imageLayout = VK_IMAGE_LAYOUT_GENERAL,
            };
            writes[i] = VkWriteDescriptorSet{
                .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                .pNext = nullptr,
                .dstSet = sets[set],
                .dstBinding = binding,
                .dstArrayElement = 0,
                .descriptorCount = 1,
                .descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                          : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .pImageInfo = &infos[i],
                .pBufferInfo = nullptr,
                .pTexelBufferView = nullptr,
            };
        }
    }
    device.GetLogical().UpdateDescriptorSets(writes, {});
}

bool FrameGen::Submit(Frame& frame, VkFormat image_format, bool generate, std::mutex& submit_mutex) {
    // Never wait on the GPU here (owner test 2026-11-30: waiting for our last work, which waits
    // for the previous game frame, held the present thread whenever the GPU was behind, and
    // Mario Kart World fell to 6 fps). Still busy: nothing this frame, and no previous frame.
    if (done.GetStatus() != VK_SUCCESS ||
        (generate && output.present_done.GetStatus() != VK_SUCCESS)) {
        has_previous = false;
        return false;
    }
    done.Reset();
    if (frame.width != width || frame.height != height || image_format != format) {
        Resize(frame.width, frame.height, image_format);
    }
    generate = generate && has_previous;
    if (generate) {
        // The last generated frame has been copied to the screen (checked above).
        output.present_done.Reset();
    }
    UpdateSets(frame);

    cmdbuf.Begin({
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .pNext = nullptr,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        .pInheritanceInfo = nullptr,
    });
    if (fresh) {
        fresh = false;
        std::vector<VkImageMemoryBarrier> barriers;
        for (VkImage image : {*previous, *quarter_previous.image, *quarter_current.image,
                              *eighth_previous.image, *eighth_current.image, *coarse_field.image,
                              *raw_field.image, *fine_field.image, *output.image}) {
            barriers.push_back(General(image, 0, VK_ACCESS_SHADER_READ_BIT |
                                                     VK_ACCESS_SHADER_WRITE_BIT |
                                                     VK_ACCESS_TRANSFER_WRITE_BIT,
                                       VK_IMAGE_LAYOUT_UNDEFINED));
        }
        cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                               VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT |
                                   VK_PIPELINE_STAGE_TRANSFER_BIT,
                               0, {}, {}, barriers);
    }
    // The game frame, just drawn by the presentation pass, read here.
    cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                           VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                           {}, {},
                           General(*frame.image,
                                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                       VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT,
                                   VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT));

    if (generate) {
        const auto pass = [&](VkPipeline pipeline, Set set, u32 w, u32 h, Parameters params) {
            cmdbuf.BindPipeline(VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
            const VkDescriptorSet descriptor = sets[set];
            cmdbuf.BindDescriptorSets(VK_PIPELINE_BIND_POINT_COMPUTE, *pipeline_layout, 0,
                                      descriptor, {});
            cmdbuf.PushConstants(*pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT, params);
            cmdbuf.Dispatch(Groups(w), Groups(h), 1);
        };
        pass(*luma_pipeline, LumaPrevious, quarter_previous.width, quarter_previous.height, {0, 1});
        pass(*luma_pipeline, LumaCurrent, quarter_current.width, quarter_current.height, {0, 1});
        ComputeToCompute(cmdbuf);
        pass(*luma_pipeline, EighthPrevious, eighth_previous.width, eighth_previous.height, {0, 0});
        pass(*luma_pipeline, EighthCurrent, eighth_current.width, eighth_current.height, {0, 0});
        ComputeToCompute(cmdbuf);
        // +-8 at 1/8 (64 frame pixels), then +-3 at 1/4 around that.
        pass(*search_pipeline, SearchCoarse, coarse_field.width, coarse_field.height, {8, 0});
        ComputeToCompute(cmdbuf);
        pass(*search_pipeline, SearchFine, raw_field.width, raw_field.height, {3, 1});
        ComputeToCompute(cmdbuf);
        pass(*smooth_pipeline, Smooth, fine_field.width, fine_field.height, {0, 0});
        ComputeToCompute(cmdbuf);
        pass(*interp_pipeline, Interp, output.width, output.height, {0, 0});
        // The presentation copy reads the generated frame next.
        const std::array<VkImageMemoryBarrier, 2> after{
            General(*output.image, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT),
            General(*previous, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT),
        };
        cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                               VK_PIPELINE_STAGE_TRANSFER_BIT, 0, {}, {}, after);
    }

    // This frame becomes the previous one.
    const VkImageCopy copy{
        .srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .srcOffset = {0, 0, 0},
        .dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .dstOffset = {0, 0, 0},
        .extent = {width, height, 1},
    };
    cmdbuf.CopyImage(*frame.image, VK_IMAGE_LAYOUT_GENERAL, *previous, VK_IMAGE_LAYOUT_GENERAL,
                     copy);
    cmdbuf.PipelineBarrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                           {}, {},
                           General(*previous, VK_ACCESS_TRANSFER_WRITE_BIT,
                                   VK_ACCESS_SHADER_READ_BIT));
    cmdbuf.End();

    const VkSemaphore wait = *frame.render_ready;
    const VkPipelineStageFlags wait_stage =
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    const VkSemaphore signal = *output.render_ready;
    const VkSubmitInfo submit{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .pNext = nullptr,
        .waitSemaphoreCount = frame.render_ready_consumed ? 0U : 1U,
        .pWaitSemaphores = &wait,
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = cmdbuf.address(),
        .signalSemaphoreCount = generate ? 1U : 0U,
        .pSignalSemaphores = &signal,
    };
    VkResult result;
    {
        std::scoped_lock lock{submit_mutex};
        result = device.GetGraphicsQueue().Submit(submit, *done);
    }
    frame.render_ready_consumed = true;
    if (result != VK_SUCCESS) {
        if (result == VK_ERROR_DEVICE_LOST) {
            device.ReportLoss();
        }
        LOG_ERROR(Render_Vulkan, "Frame generation: submit failed ({})", static_cast<int>(result));
        // Nothing will signal the fences now.
        done = device.GetLogical().CreateFence({
            .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
            .pNext = nullptr,
            .flags = VK_FENCE_CREATE_SIGNALED_BIT,
        });
        if (generate) {
            output.present_done = device.GetLogical().CreateFence({
                .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                .pNext = nullptr,
                .flags = VK_FENCE_CREATE_SIGNALED_BIT,
            });
        }
        has_previous = false;
        return false;
    }
    has_previous = true;
    return generate;
}

} // namespace Vulkan
