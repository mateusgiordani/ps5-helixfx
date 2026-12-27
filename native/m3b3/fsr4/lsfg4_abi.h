// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>

namespace lsfg::v2 {
// Little-endian HXLSFG01 profile. Read with memcpy (no alignment assumed).
// Header, 33 rows, directory, 5 sections, then contiguous payloads.
// SHA-256 covers the entire file with bytes [64,96) zero. CRC32 is IEEE.
static_assert(std::endian::native == std::endian::little);
struct Header {
    char magic[8];
    uint16_t headerSize, rowSize, major, minor; // 96,24,4,0
    uint32_t count, abi; // 33,2
    uint64_t bytes;
    uint8_t source[32], digest[32];
};
// Rows 0..31 have both IDs 401..432. Row 30 has bit 0 (R16F).
// Row 32 repeats both IDs 404 with bit 1 (RGB10_A2), selected by the
// player instead of row 3 for HDR. All file offsets are absolute.
struct Row { uint32_t logical, resource, offset, words, crc, flags; };
struct Directory { uint32_t count, reserved; }; // offset 888
struct Section { char tag[4]; uint32_t offset, bytes, crc; };
struct Profile { uint16_t width, height; uint32_t scale; };
// SHDR followed by GRPH in this order, scales rounded to nearest Q16.16.
inline constexpr Profile profiles[] = {
    {3840,2160,16384}, {3840,2160,21627}, {3840,2160,32768}, {2560,1440,32768}
};
struct Graph {
    uint16_t width, height;
    uint32_t scale;
    uint16_t states, images, passes, binds;
    uint32_t heap;
};
enum Format : uint8_t { RGBA8=1, RG16F, R16F };
enum Role : uint8_t { Work, Newer, Older, Scratch, Added };
struct Image {
    uint8_t format, role, flags, reserved; // bits 0 persistent, 1 clear on reset
    uint16_t width, height;
    uint32_t offset, bytes; // relative to linear heap, both zero for external roles
};
struct Pass {
    uint16_t row, list, x, y; // list = 2*state + (real=0, added=1)
    uint32_t first;
    uint16_t count, level; // serial dependency level = absolute pass index
};
// Ordered descriptor slots starting at 0 for 401/404, 1 otherwise.
// Samplers use linear filtering with zero border (1) or edge clamp (2).
struct Bind {
    uint8_t kind, sampler; // 0 UBO, 1 sampled, 2 storage. Non-sampled sampler = 0
    uint16_t image; // UBO sentinel 0xffff
};
static_assert(sizeof(Header)==96 && offsetof(Header,digest)==64 && sizeof(Row)==24 &&
              sizeof(Directory)==8 && sizeof(Section)==16 && sizeof(Graph)==20 &&
              sizeof(Image)==16 && sizeof(Pass)==16 && sizeof(Bind)==4);
inline constexpr unsigned maxImages = 512, maxPasses = 512, maxBinds = 17;
inline constexpr size_t maxGraph = sizeof(Graph)+maxImages*sizeof(Image)+
    4*maxPasses*(sizeof(Pass)+maxBinds*sizeof(Bind));
} // namespace lsfg::v2
