// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>
#include <stdlib.h>

// Raw RFC 1951 blocks from pack_spv.py. The output itself is the sliding window.
struct spv_blob {
    const uint8_t *data;
    uint32_t bytes, crc;
};

namespace spv_inflate {
struct bits {
    const uint8_t *p, *end;
    unsigned value = 0, count = 0;
    bool failed = false;

    unsigned get(unsigned n)
    {
        while (count < n) {
            if (p == end) {
                failed = true;
                return 0;
            }
            value |= unsigned(*p++) << count;
            count += 8;
        }
        unsigned result = value & ((1u << n) - 1);
        value >>= n;
        count -= n;
        return result;
    }
};

struct tree {
    uint16_t counts[16], symbols[288];

    bool build(const uint8_t *lens, unsigned n, bool code_lengths = false)
    {
        for (auto &c : counts) c = 0;
        for (unsigned i = 0; i < n; ++i) ++counts[lens[i]];
        unsigned offset[16], used = 0;
        int unused = 1;
        for (unsigned i = 1; i <= 15; ++i) {
            unused = 2 * unused - counts[i];
            if (unused < 0) return false;
            offset[i] = used;
            used += counts[i];
        }
        // A single one-bit code or an empty distance alphabet is legal.
        if (unused && (code_lengths || used != counts[1])) return false;
        for (unsigned i = 0; i < n; ++i)
            if (lens[i]) symbols[offset[lens[i]]++] = i;
        return true;
    }

    unsigned read(bits &in) const
    {
        unsigned code = 0, first = 0;
        for (unsigned i = 1; i <= 15; ++i) {
            code = 2 * code + in.get(1);
            if (code < counts[i]) return symbols[first + code];
            code -= counts[i];
            first += counts[i];
        }
        in.failed = true;
        return 0;
    }
};

static bool tables(bits &in, unsigned type, tree &lit, tree &dist)
{
    uint8_t lens[320];
    if (type == 1) {
        for (unsigned i = 0; i < 288; ++i)
            lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        for (unsigned i = 288; i < 320; ++i) lens[i] = 5;
        return lit.build(lens, 288) && dist.build(lens + 288, 32);
    }
    unsigned nl = in.get(5) + 257, nd = in.get(5) + 1, nc = in.get(4) + 4;
    if (nl > 286 || nd > 30) return false;
    constexpr uint8_t order[] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    uint8_t cl[19] = {};
    for (unsigned i = 0; i < nc; ++i) cl[order[i]] = in.get(3);
    if (!lit.build(cl, 19, true)) return false;
    for (unsigned i = 0; i < nl + nd;) {
        unsigned c = lit.read(in);
        if (in.failed || (c == 16 && !i)) return false;
        unsigned repeat = c < 16 ? 1 : c == 18 ? 11 + in.get(7) : 3 + in.get(c - 14);
        if (repeat > nl + nd - i) return false;
        uint8_t v = c < 16 ? c : c == 16 ? lens[i - 1] : 0;
        while (repeat--) lens[i++] = v;
    }
    return lens[256] && lit.build(lens, nl) && dist.build(lens + nl, nd);
}

static bool unpack(spv_blob src, uint8_t *out, unsigned size)
{
    bits in{src.data, src.data + src.bytes};
    unsigned pos = 0;
    bool last;
    do {
        last = in.get(1);
        unsigned type = in.get(2);
        if (in.failed || type == 3) return false;
        if (!type) {
            in.get(in.count); // align to next byte
            unsigned len = in.get(16);
            if (in.get(16) != (len ^ 65535u) || in.failed || len > size - pos ||
                unsigned(in.end - in.p) < len) return false;
            while (len--) out[pos++] = *in.p++;
            continue;
        }
        tree lit, dist;
        if (!tables(in, type, lit, dist)) return false;
        for (;;) {
            unsigned c = lit.read(in);
            if (in.failed || c > 285) return false;
            if (c == 256) break;
            if (c < 256) {
                if (pos == size) return false;
                out[pos++] = c;
                continue;
            }
            constexpr uint16_t base[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,
                                         35,43,51,59,67,83,99,115,131,163,195,227,258};
            c -= 257;
            unsigned len = base[c] + in.get(c < 8 || c == 28 ? 0 : c / 4 - 1);
            unsigned d = dist.read(in);
            if (d >= 30) return false;
            unsigned extra = d < 4 ? 0 : d / 2 - 1;
            unsigned back = d < 4 ? d + 1 : 1 + ((2 + (d & 1)) << extra) + in.get(extra);
            if (in.failed || back > pos || len > size - pos) return false;
            while (len--) {
                out[pos] = out[pos - back];
                ++pos;
            }
        }
    } while (!last);
    if (pos != size || in.p != in.end || in.value) return false;
    uint32_t crc = ~0u;
    for (unsigned i = 0; i < size; ++i) {
        crc ^= out[i];
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
    }
    return ~crc == src.crc;
}
} // namespace spv_inflate

enum class spv_wave_policy { SPV_WAVE_PRESERVE, SPV_WAVE_FORCE32, SPV_WAVE_FORCE64 };

static bool spv_create_module(VkDevice device, spv_blob src, uint32_t words, VkShaderModule *module, spv_wave_policy policy = spv_wave_policy::SPV_WAVE_PRESERVE)
{
    if (words < 5 || words > 512 * 1024 / 4) return false;
    VkShaderModuleCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = words * 4;
    auto *data = static_cast<uint32_t *>(malloc(info.codeSize));
    if (!data) return false;
    info.pCode = data;
    bool ok = spv_inflate::unpack(src, reinterpret_cast<uint8_t *>(data), info.codeSize) &&
              data[0] == 0x07230203;
    if (ok) {
        switch (policy) {
        case spv_wave_policy::SPV_WAVE_PRESERVE: break;
        case spv_wave_policy::SPV_WAVE_FORCE32: data[2] = 0x4832u; break;
        case spv_wave_policy::SPV_WAVE_FORCE64:
            if (data[2] == 0x4832u) data[2] = 0;
            break;
        default: ok = false;
        }
    }
    if (ok) ok = vkCreateShaderModule(device, &info, nullptr, module) == VK_SUCCESS;
    free(data);
    return ok;
}
