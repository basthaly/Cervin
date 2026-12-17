// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

#include "common/alignment.h"
#include "common/fritchii_write_ring.h"
#include "common/literals.h"
#include "common/logging.h"
#include "common/scratch_buffer.h"
#include "video_core/engines/sw_blitter/blitter.h"
#include "video_core/engines/sw_blitter/converter.h"
#include "video_core/guest_memory.h"
#include "video_core/memory_manager.h"
#include "video_core/surface.h"
#include "video_core/textures/decoders.h"
#include "video_core/textures/workers.h"

namespace Tegra {
class MemoryManager;
}

using VideoCore::Surface::BytesPerBlock;
using VideoCore::Surface::PixelFormatFromRenderTargetFormat;

namespace Tegra::Engines::Blitter {

using namespace Texture;
using namespace Common::Literals;

namespace {

constexpr size_t ir_components = 4;

void NearestNeighbor(std::span<const u8> input, std::span<u8> output, u32 src_width, u32 src_height,
                     u32 dst_width, u32 dst_height, size_t bpp) {
    const size_t dx_du = std::llround((static_cast<f64>(src_width) / dst_width) * (1ULL << 32));
    const size_t dy_dv = std::llround((static_cast<f64>(src_height) / dst_height) * (1ULL << 32));
    size_t src_y = 0;
    for (u32 y = 0; y < dst_height; y++) {
        size_t src_x = 0;
        for (u32 x = 0; x < dst_width; x++) {
            const size_t read_from = ((src_y * src_width + src_x) >> 32) * bpp;
            const size_t write_to = (y * dst_width + x) * bpp;

            std::memcpy(&output[write_to], &input[read_from], bpp);
            src_x += dx_du;
        }
        src_y += dy_dv;
    }
}

void NearestNeighborFast(std::span<const f32> input, std::span<f32> output, u32 src_width,
                         u32 src_height, u32 dst_width, u32 dst_height) {
    const size_t dx_du = std::llround((static_cast<f64>(src_width) / dst_width) * (1ULL << 32));
    const size_t dy_dv = std::llround((static_cast<f64>(src_height) / dst_height) * (1ULL << 32));
    size_t src_y = 0;
    for (u32 y = 0; y < dst_height; y++) {
        size_t src_x = 0;
        for (u32 x = 0; x < dst_width; x++) {
            const size_t read_from = ((src_y * src_width + src_x) >> 32) * ir_components;
            const size_t write_to = (y * dst_width + x) * ir_components;

            std::memcpy(&output[write_to], &input[read_from], sizeof(f32) * ir_components);
            src_x += dx_du;
        }
        src_y += dy_dv;
    }
}

void Bilinear(std::span<const f32> input, std::span<f32> output, size_t src_width,
              size_t src_height, size_t dst_width, size_t dst_height) {
    const auto bilinear_sample = [](std::span<const f32> x0_y0, std::span<const f32> x1_y0,
                                    std::span<const f32> x0_y1, std::span<const f32> x1_y1,
                                    f32 weight_x, f32 weight_y) {
        std::array<f32, ir_components> result{};
        for (size_t i = 0; i < ir_components; i++) {
            const f32 a = std::lerp(x0_y0[i], x1_y0[i], weight_x);
            const f32 b = std::lerp(x0_y1[i], x1_y1[i], weight_x);
            result[i] = std::lerp(a, b, weight_y);
        }
        return result;
    };
    const f32 dx_du =
        dst_width > 1 ? static_cast<f32>(src_width - 1) / static_cast<f32>(dst_width - 1) : 0.f;
    const f32 dy_dv =
        dst_height > 1 ? static_cast<f32>(src_height - 1) / static_cast<f32>(dst_height - 1) : 0.f;
    for (u32 y = 0; y < dst_height; y++) {
        for (u32 x = 0; x < dst_width; x++) {
            const f32 x_low = std::floor(static_cast<f32>(x) * dx_du);
            const f32 y_low = std::floor(static_cast<f32>(y) * dy_dv);
            const f32 x_high = std::ceil(static_cast<f32>(x) * dx_du);
            const f32 y_high = std::ceil(static_cast<f32>(y) * dy_dv);
            const f32 weight_x = (static_cast<f32>(x) * dx_du) - x_low;
            const f32 weight_y = (static_cast<f32>(y) * dy_dv) - y_low;

            const auto read_src = [&](f32 in_x, f32 in_y) {
                const size_t read_from =
                    ((static_cast<size_t>(in_x) * src_width + static_cast<size_t>(in_y)) >> 32) *
                    ir_components;
                return std::span<const f32>(&input[read_from], ir_components);
            };

            auto x0_y0 = read_src(x_low, y_low);
            auto x1_y0 = read_src(x_high, y_low);
            auto x0_y1 = read_src(x_low, y_high);
            auto x1_y1 = read_src(x_high, y_high);

            const auto result = bilinear_sample(x0_y0, x1_y0, x0_y1, x1_y1, weight_x, weight_y);

            const size_t write_to = (y * dst_width + x) * ir_components;

            std::memcpy(&output[write_to], &result, sizeof(f32) * ir_components);
        }
    }
}

template <bool unpack>
void ProcessPitchLinear(std::span<const u8> input, std::span<u8> output, size_t extent_x,
                        size_t extent_y, u32 pitch, u32 x0, u32 y0, size_t bpp) {
    const size_t base_offset = x0 * bpp;
    const size_t copy_size = extent_x * bpp;
    for (size_t y = 0; y < extent_y; y++) {
        const size_t first_offset = (y + y0) * pitch + base_offset;
        const size_t second_offset = y * extent_x * bpp;
        u8* write_to = unpack ? &output[first_offset] : &output[second_offset];
        const u8* read_from = unpack ? &input[second_offset] : &input[first_offset];
        std::memcpy(write_to, read_from, copy_size);
    }
}

struct SubSurface {
    u64 offset;    ///< From the surface's address
    size_t size;   ///< Bytes
    u32 height;    ///< Lines the part has
    u32 origin_y;  ///< The blit's first line in it
};

// The part of a surface a blit covers: the rows of blocks (block linear) or the lines (pitch) from
// its first line to its last. A tile copied into a layer of a large texture used to read and write
// back the whole layer (64-256 MiB), which also gave every block of a Switch 2 sparse layer memory.
SubSurface CoveredRows(const Fermi2D::Surface& surface, u32 bytes_per_pixel, s32 x0, s32 y0,
                       u32 extent_x, u32 extent_y, size_t surface_size) {
    const SubSurface whole{0, surface_size, surface.height, static_cast<u32>(y0)};
    if (x0 < 0 || y0 < 0 || extent_y == 0) {
        return whole;
    }
    const u64 first_line = static_cast<u32>(y0);
    if (surface.linear == Fermi2D::MemoryLayout::BlockLinear) {
        if (surface.depth != 1) {
            return whole;
        }
        const u32 block_height = surface.block_height;
        const u32 block_depth = surface.block_depth;
        const u32 lines_shift = GOB_SIZE_Y_SHIFT + block_height;
        const u64 row_size =
            u64{Common::AlignUpLog2(surface.width * bytes_per_pixel, GOB_SIZE_X_SHIFT)}
            << (lines_shift + block_depth);
        const u64 first_row = first_line >> lines_shift;
        const u64 rows = ((first_line + extent_y - 1) >> lines_shift) - first_row + 1;
        const SubSurface part{first_row * row_size, static_cast<size_t>(rows * row_size),
                              static_cast<u32>(rows << lines_shift),
                              static_cast<u32>(first_line - (first_row << lines_shift))};
        return part.offset + part.size <= surface_size ? part : whole;
    }
    const u64 size = (extent_y - 1) * u64{surface.pitch} +
                     (static_cast<u64>(x0) + extent_x) * bytes_per_pixel;
    const SubSurface part{first_line * surface.pitch, static_cast<size_t>(size), extent_y, 0};
    return part.offset + part.size <= surface_size ? part : whole;
}

/// Runs copy(first_line, lines) over all the lines, in parts shared between the idle texture
/// workers and the caller, and returns once all are done. The caller takes every part no worker
/// has started, so a busy pool costs no more than one thread doing all of it.
template <typename Copy>
void ForLines(u32 lines, size_t line_bytes, const Copy& copy) {
    constexpr size_t PartBytes = 512_KiB;
    constexpr u32 MaxHelpers = 7;
    const u32 lines_per_part =
        static_cast<u32>(std::clamp<size_t>(PartBytes / (std::max)(line_bytes, size_t{1}), 1,
                                            (std::max)(lines, 1U)));
    const u32 parts = (lines + lines_per_part - 1) / lines_per_part;
    if (parts < 2) {
        copy(0U, lines);
        return;
    }
    struct Job {
        const Copy* copy;
        u32 lines;
        u32 lines_per_part;
        u32 parts;
        std::atomic<u32> next{};
        std::atomic<u32> done{};

        void Run() {
            for (u32 part = next.fetch_add(1, std::memory_order_relaxed); part < parts;
                 part = next.fetch_add(1, std::memory_order_relaxed)) {
                const u32 first = part * lines_per_part;
                (*copy)(first, (std::min)(lines - first, lines_per_part));
                done.fetch_add(1, std::memory_order_release);
                done.notify_all();
            }
        }
    };
    // Shared with the helpers: one that starts after the caller is done finds no part left and
    // touches nothing else.
    const auto job = std::make_shared<Job>();
    job->copy = &copy;
    job->lines = lines;
    job->lines_per_part = lines_per_part;
    job->parts = parts;
    auto& pool = GetThreadWorkers();
    for (u32 i = 0; i < (std::min)(parts - 1, MaxHelpers); ++i) {
        if (!pool.TryQueueWork([job] { job->Run(); })) {
            break;
        }
    }
    job->Run();
    for (u32 done = job->done.load(std::memory_order_acquire); done < parts;
         done = job->done.load(std::memory_order_acquire)) {
        job->done.wait(done, std::memory_order_acquire);
    }
}

/// SwizzleSubrect (to_tiled) or UnswizzleSubrect of one blit's lines, on several threads when
/// there is enough to copy. `linear` holds just those lines, without gaps between them.
void CopySubrect(bool to_tiled, std::span<u8> output, std::span<const u8> input,
                 u32 bytes_per_pixel, const Fermi2D::Surface& surface, u32 height, u32 origin_x,
                 u32 origin_y, u32 extent_x, u32 extent_y) {
    const u32 pitch = extent_x * bytes_per_pixel;
    const auto copy = [&](u32 first_line, u32 lines) {
        const size_t linear_offset = size_t{first_line} * pitch;
        if (to_tiled) {
            SwizzleSubrect(output, input.subspan(linear_offset), bytes_per_pixel, surface.width,
                           height, surface.depth, origin_x, origin_y + first_line, extent_x, lines,
                           surface.block_height, surface.block_depth, pitch);
        } else {
            UnswizzleSubrect(output.subspan(linear_offset), input, bytes_per_pixel, surface.width,
                             height, surface.depth, origin_x, origin_y + first_line, extent_x,
                             lines, surface.block_height, surface.block_depth, pitch);
        }
    };
    // Lines past a slice's height go on in the next slice: those blits stay in one piece.
    if (surface.depth != 1 || origin_y >= height || extent_y > height - origin_y) {
        copy(0U, extent_y);
        return;
    }
    ForLines(extent_y, pitch, copy);
}

struct BlitBuffers {
    Common::ScratchBuffer<u8> tmp_buffer;
    Common::ScratchBuffer<u8> src_buffer;
    Common::ScratchBuffer<u8> dst_buffer;
    Common::ScratchBuffer<f32> intermediate_src;
    Common::ScratchBuffer<f32> intermediate_dst;

    [[nodiscard]] size_t Capacity() const noexcept {
        return tmp_buffer.capacity() + src_buffer.capacity() + dst_buffer.capacity() +
               (intermediate_src.capacity() + intermediate_dst.capacity()) * sizeof(f32);
    }

    /// Frees the buffers larger than `largest`, and all of them when they still hold over `total`.
    void Trim(size_t largest, size_t total) {
        for (auto* const buffer : {&tmp_buffer, &src_buffer, &dst_buffer}) {
            if (buffer->capacity() > largest) {
                buffer->release();
            }
        }
        for (auto* const buffer : {&intermediate_src, &intermediate_dst}) {
            if (buffer->capacity() * sizeof(f32) > largest) {
                buffer->release();
            }
        }
        if (Capacity() > total) {
            *this = BlitBuffers{};
        }
    }
};

/// The buffers every 2D engine's blits use, one blit at a time. Each engine used to have its own
/// and freed the large ones after every blit (kept, they were 256 MiB across title 1's engines):
/// a race of Mario Kart World then took tens of thousands of page faults in one frame, and the
/// game stuttered.
struct SharedBlitBuffers {
    std::mutex mutex;
    BlitBuffers buffers;
};

SharedBlitBuffers& GetSharedBlitBuffers() {
    static SharedBlitBuffers shared;
    return shared;
}

} // namespace

struct SoftwareBlitEngine::BlitEngineImpl {
    /// For a blit that finds the shared buffers in use by another thread's.
    BlitBuffers own_buffers;
    ConverterFactory converter_factory;
};

SoftwareBlitEngine::SoftwareBlitEngine(MemoryManager& memory_manager_)
    : memory_manager{memory_manager_} {
    impl = std::make_unique<BlitEngineImpl>();
}

SoftwareBlitEngine::~SoftwareBlitEngine() = default;

bool SoftwareBlitEngine::Blit(Fermi2D::Surface& src, Fermi2D::Surface& dst,
                              Fermi2D::Config& config) {
    const Common::WriteRing::SiteScope write_site{"software blit (Fermi2D)", false};
    const auto get_surface_size = [](Fermi2D::Surface& surface, u32 bytes_per_pixel) {
        if (surface.linear == Fermi2D::MemoryLayout::BlockLinear) {
            return CalculateSize(true, bytes_per_pixel, surface.width, surface.height,
                                 surface.depth, surface.block_height, surface.block_depth);
        }
        return static_cast<size_t>(surface.pitch * surface.height);
    };

    const u32 src_extent_x = config.src_x1 - config.src_x0;
    const u32 src_extent_y = config.src_y1 - config.src_y0;

    const u32 dst_extent_x = config.dst_x1 - config.dst_x0;
    const u32 dst_extent_y = config.dst_y1 - config.dst_y0;
    // Both sizes below drive the row arithmetic of this software copy, and the destination ones
    // are used for writes. Guessing four bytes per pixel for an undecodable format makes a copy
    // write past the end of the bounded span, so refuse the blit instead of guessing. The
    // accelerated path does not use these and is not affected.
    const auto src_pixel_format = VideoCore::Surface::TryPixelFormatFromRenderTargetFormat(src.format);
    const auto dst_pixel_format = VideoCore::Surface::TryPixelFormatFromRenderTargetFormat(dst.format);
    if (!src_pixel_format || !dst_pixel_format) {
        static std::mutex mutex;
        static std::set<u32> logged;
        bool should_log = false;
        {
            const std::scoped_lock lock{mutex};
            const u32 undecoded = src_pixel_format ? static_cast<u32>(dst.format)
                                                  : static_cast<u32>(src.format);
            should_log = logged.size() < 8 && logged.emplace(undecoded).second;
        }
        if (should_log) {
            LOG_CRITICAL(HW_GPU,
                         "SoftwareBlit: undecodable {} format, skipping the copy instead of "
                         "guessing a pixel size",
                         src_pixel_format ? "destination" : "source");
        }
        return false;
    }
    // Never waits for the buffers: the thread that has them may itself be waiting for this one
    // (reading the source can flush host GPU memory).
    auto& shared = GetSharedBlitBuffers();
    const std::unique_lock shared_lock{shared.mutex, std::try_to_lock};
    BlitBuffers& buffers = shared_lock ? shared.buffers : impl->own_buffers;
    const auto blit_start = std::chrono::steady_clock::now();

    const auto src_bytes_per_pixel = BytesPerBlock(*src_pixel_format);
    const auto dst_bytes_per_pixel = BytesPerBlock(*dst_pixel_format);
    const size_t src_size = get_surface_size(src, src_bytes_per_pixel);
    const SubSurface src_part = CoveredRows(src, src_bytes_per_pixel, config.src_x0, config.src_y0,
                                            src_extent_x, src_extent_y, src_size);

    Tegra::Memory::GpuGuestMemory<u8, Tegra::Memory::GuestMemoryFlags::SafeRead> tmp_buffer(
        memory_manager, src.Address() + src_part.offset, src_part.size, &buffers.tmp_buffer);
    const auto read_end = std::chrono::steady_clock::now();

    const size_t src_copy_size = src_extent_x * src_extent_y * src_bytes_per_pixel;
    const size_t dst_copy_size = dst_extent_x * dst_extent_y * dst_bytes_per_pixel;

    buffers.src_buffer.resize_destructive(src_copy_size);

    const bool no_passthrough =
        src.format != dst.format || src_extent_x != dst_extent_x || src_extent_y != dst_extent_y;

    const auto conversion_phase_same_format = [&]() {
        NearestNeighbor(buffers.src_buffer, buffers.dst_buffer, src_extent_x, src_extent_y,
                        dst_extent_x, dst_extent_y, dst_bytes_per_pixel);
    };

    const auto conversion_phase_ir = [&]() {
        auto* input_converter = impl->converter_factory.GetFormatConverter(src.format);
        buffers.intermediate_src.resize_destructive((src_copy_size / src_bytes_per_pixel) *
                                                  ir_components);
        buffers.intermediate_dst.resize_destructive((dst_copy_size / dst_bytes_per_pixel) *
                                                  ir_components);
        input_converter->ConvertTo(buffers.src_buffer, buffers.intermediate_src);

        if (config.filter != Fermi2D::Filter::Bilinear) {
            NearestNeighborFast(buffers.intermediate_src, buffers.intermediate_dst, src_extent_x,
                                src_extent_y, dst_extent_x, dst_extent_y);
        } else {
            Bilinear(buffers.intermediate_src, buffers.intermediate_dst, src_extent_x, src_extent_y,
                     dst_extent_x, dst_extent_y);
        }

        auto* output_converter = impl->converter_factory.GetFormatConverter(dst.format);
        output_converter->ConvertFrom(buffers.intermediate_dst, buffers.dst_buffer);
    };

    // Do actual Blit

    buffers.dst_buffer.resize_destructive(dst_copy_size);
    if (src.linear == Fermi2D::MemoryLayout::BlockLinear) {
        CopySubrect(false, buffers.src_buffer, tmp_buffer, src_bytes_per_pixel, src,
                    src_part.height, config.src_x0, src_part.origin_y, src_extent_x, src_extent_y);
    } else {
        ProcessPitchLinear<false>(tmp_buffer, buffers.src_buffer, src_extent_x, src_extent_y,
                                  src.pitch, config.src_x0, src_part.origin_y, src_bytes_per_pixel);
    }

    // Conversion Phase
    if (no_passthrough) {
        if (src.format != dst.format || config.filter == Fermi2D::Filter::Bilinear) {
            conversion_phase_ir();
        } else {
            conversion_phase_same_format();
        }
    } else {
        buffers.dst_buffer.swap(buffers.src_buffer);
    }

    const size_t dst_size = get_surface_size(dst, dst_bytes_per_pixel);
    const SubSurface dst_part = CoveredRows(dst, dst_bytes_per_pixel, config.dst_x0, config.dst_y0,
                                            dst_extent_x, dst_extent_y, dst_size);
    {
        Tegra::Memory::GpuGuestMemoryScoped<u8, Tegra::Memory::GuestMemoryFlags::SafeReadWrite>
            tmp_buffer2(memory_manager, dst.Address() + dst_part.offset, dst_part.size,
                        &buffers.tmp_buffer);

        if (dst.linear == Fermi2D::MemoryLayout::BlockLinear) {
            CopySubrect(true, tmp_buffer2, buffers.dst_buffer, dst_bytes_per_pixel, dst,
                        dst_part.height, config.dst_x0, dst_part.origin_y, dst_extent_x,
                        dst_extent_y);
        } else {
            ProcessPitchLinear<true>(buffers.dst_buffer, tmp_buffer2, dst_extent_x, dst_extent_y,
                                     dst.pitch, config.dst_x0, dst_part.origin_y,
                                     static_cast<size_t>(dst_bytes_per_pixel));
        }
    } // tmp_buffer2 writes the destination back here
    if (shared_lock) {
        buffers.Trim(64_MiB, 160_MiB);
    } else {
        buffers.Trim(2_MiB, 8_MiB);
    }

    const auto blit_end = std::chrono::steady_clock::now();
    if (blit_end - blit_start >= std::chrono::milliseconds{4}) [[unlikely]] {
        static std::atomic<u32> logged{};
        if (logged.fetch_add(1, std::memory_order_relaxed) < 400) {
            const auto ms = [](auto duration) {
                return std::chrono::duration<f64, std::milli>(duration).count();
            };
            LOG_INFO(HW_GPU,
                     "Software 2D copy: {:.1f} ms ({:.1f} reading), {:#x} {}x{} of {}x{} format "
                     "{:#x} linear {} -> {:#x} {}x{} of {}x{} format {:#x} linear {}; {} and {} "
                     "KiB of guest memory, shared buffers {}",
                     ms(blit_end - blit_start), ms(read_end - blit_start), src.Address(),
                     src_extent_x, src_extent_y, src.width, src.height,
                     static_cast<u32>(src.format), static_cast<u32>(src.linear), dst.Address(),
                     dst_extent_x, dst_extent_y, dst.width, dst.height,
                     static_cast<u32>(dst.format), static_cast<u32>(dst.linear),
                     src_part.size >> 10, dst_part.size >> 10, shared_lock.owns_lock());
        }
    }
    return true;
}

} // namespace Tegra::Engines::Blitter
