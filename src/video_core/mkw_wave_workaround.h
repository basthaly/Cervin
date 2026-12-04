// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <cstdlib>
#include <span>

#include "shader_recompiler/frontend/ampere/program_override.h"

namespace VideoCommon {

/// Mario Kart World's water waves (port of Eglantine 39a33c4a7, from Lichii #553; owner
/// 2026-11-30: water bugs online). The wave shader reads a ground height map the game leaves
/// empty in places; with both heights zero it took the spot for deep water and drew waves over
/// it. There the wave strength now comes out as 1.0 only for that entirely empty pair; real
/// shallows (equal heights that aren't zero) and dry ground (negative depth) keep the game's
/// own value. Only this exact program (size and fingerprint), so nothing else changes.
inline bool ApplyMkwZeroDepthFallback(std::span<const Shader::Ampere::Instruction> source,
                                      Shader::Ampere::LoweredProgram& program) {
    // CERVIN_MKW_WAVE_FIX=0 leaves the shader as the game made it (owner 2026-12-04: Lakitu kept
    // putting the kart back in a loop in Survival with it on; to find out if this is why).
    static const bool enabled = [] {
        const char* const value = std::getenv("CERVIN_MKW_WAVE_FIX");
        return value == nullptr || value[0] != '0';
    }();
    if (!enabled || !program || source.size_bytes() != 0x3b0 ||
        Shader::Ampere::NativeProgramKey(source) != 0x5a4f3726590efb17ULL ||
        program.source_instruction_offsets.size() != source.size()) {
        return false;
    }
    constexpr size_t next_source = 0x2d0 / sizeof(Shader::Ampere::Instruction);
    const size_t insert = program.source_instruction_offsets[next_source];
    if (insert > program.instructions.size() ||
        (next_source != 0 && program.source_instruction_offsets[next_source - 1] > insert)) {
        return false;
    }
    // At this point R8=(water-ground)*20, R9=water and R4=saturate(R8).
    constexpr u64 always = u64{7} << 16;
    constexpr std::array<u64, 3> fallback{
        // LOP.OR R250, R8, R9 (PT destination; no live predicate is changed).
        0x5c40000000000000ULL | always | 250 | (u64{8} << 8) | (u64{9} << 20) |
            (u64{1} << 41) | (u64{7} << 48),
        // ISET.EQ.U32.AND with float-result mode: 1.0 if empty, otherwise 0.
        0x5b50000000000000ULL | always | 250 | (u64{250} << 8) | (u64{255} << 20) |
            (u64{7} << 39) | (u64{1} << 44) | (u64{2} << 49),
        // Empty input has R4=0; other input ORs with zero and stays unchanged.
        0x5c40000000000000ULL | always | 4 | (u64{4} << 8) | (u64{250} << 20) |
            (u64{1} << 41) | (u64{7} << 48),
    };
    program.instructions.insert(program.instructions.begin() + static_cast<std::ptrdiff_t>(insert),
                                fallback.begin(), fallback.end());
    // This exact shader has no branches or calls; its predicated EXITs need no relocation.
    for (size_t index = next_source; index < program.source_instruction_offsets.size(); ++index) {
        program.source_instruction_offsets[index] += static_cast<u32>(fallback.size());
    }
    return true;
}

} // namespace VideoCommon
