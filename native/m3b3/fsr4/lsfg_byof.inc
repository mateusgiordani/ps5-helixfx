// SPDX-License-Identifier: GPL-3.0-or-later
// SHA-256 compression adapted from native/tool/hash.hpp, Copyright (C) 2026 BlackBearReloaded.
#pragma once
#include "lsfg4_graph.h"
#include <new>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace lsfg {
struct ShaderScratch {
    void *(*allocate)(size_t);
    void (*release)(void *);
    ShaderScratch(void *(*a)(size_t), void (*r)(void *)) : allocate(a), release(r) {}
};

class PackSha256 {
    std::array<std::uint32_t, 8> state{0x6A09E667U, 0xBB67AE85U, 0x3C6EF372U, 0xA54FF53AU,
                                       0x510E527FU, 0x9B05688CU, 0x1F83D9ABU, 0x5BE0CD19U};

    uint8_t block[64];
    size_t used = 0;
    uint64_t bytes = 0;

    static uint32_t be(const uint8_t *p)
    {
        return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    }

    void compress()
    {
        constexpr std::array<std::uint32_t, 64> k{
            0x428A2F98U, 0x71374491U, 0xB5C0FBCFU, 0xE9B5DBA5U, 0x3956C25BU, 0x59F111F1U, 0x923F82A4U,
            0xAB1C5ED5U, 0xD807AA98U, 0x12835B01U, 0x243185BEU, 0x550C7DC3U, 0x72BE5D74U, 0x80DEB1FEU,
            0x9BDC06A7U, 0xC19BF174U, 0xE49B69C1U, 0xEFBE4786U, 0x0FC19DC6U, 0x240CA1CCU, 0x2DE92C6FU,
            0x4A7484AAU, 0x5CB0A9DCU, 0x76F988DAU, 0x983E5152U, 0xA831C66DU, 0xB00327C8U, 0xBF597FC7U,
            0xC6E00BF3U, 0xD5A79147U, 0x06CA6351U, 0x14292967U, 0x27B70A85U, 0x2E1B2138U, 0x4D2C6DFCU,
            0x53380D13U, 0x650A7354U, 0x766A0ABBU, 0x81C2C92EU, 0x92722C85U, 0xA2BFE8A1U, 0xA81A664BU,
            0xC24B8B70U, 0xC76C51A3U, 0xD192E819U, 0xD6990624U, 0xF40E3585U, 0x106AA070U, 0x19A4C116U,
            0x1E376C08U, 0x2748774CU, 0x34B0BCB5U, 0x391C0CB3U, 0x4ED8AA4AU, 0x5B9CCA4FU, 0x682E6FF3U,
            0x748F82EEU, 0x78A5636FU, 0x84C87814U, 0x8CC70208U, 0x90BEFFFAU, 0xA4506CEBU, 0xBEF9A3F7U,
            0xC67178F2U};
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i)
            w[i] = be(block + i * 4);
        for (std::size_t i = 16; i < w.size(); ++i)
        {
            const std::uint32_t s0 =
                std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 =
                std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        auto [a, b, c, d, e, f, g, h] = state;
        for (std::size_t i = 0; i < w.size(); ++i)
        {
            const std::uint32_t s1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
            const std::uint32_t choose = (e & f) ^ (~e & g);
            const std::uint32_t t1 = h + s1 + choose + k[i] + w[i];
            const std::uint32_t s0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
            const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = s0 + majority;
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state[0] += a;
        state[1] += b;
        state[2] += c;
        state[3] += d;
        state[4] += e;
        state[5] += f;
        state[6] += g;
        state[7] += h;
    }

public:
    void update(const uint8_t *p, size_t n)
    {
        bytes += n;
        while (n) {
            size_t take = n < 64-used ? n : 64-used;
            memcpy(block+used, p, take);
            used += take;
            p += take;
            n -= take;
            if (used == 64) {
                compress();
                used = 0;
            }
        }
    }

    bool matches(const uint8_t *digest)
    {
        uint8_t pad[72] = {0x80};
        size_t n = used < 56 ? 56-used : 120-used;
        for (unsigned i = 0; i < 8; ++i)
            pad[n+7-i] = uint8_t((bytes*8) >> (8*i));
        update(pad, n+8);
        for (unsigned i = 0; i < 8; ++i)
            if (be(digest+4*i) != state[i]) return false;
        return true;
    }
};

// A worker owns the handle from validation through the last module creation.
// The table stays private, and each payload is checked again on the same fd.
class ShaderPack {
    friend class ShaderPackV2;
    int fd = -1;
    uint8_t rows[25][24];
    bool ready = false;

    static uint32_t le(const uint8_t *p)
    {
        return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }

    bool exact(void *dst, size_t n)
    {
        auto p = static_cast<uint8_t *>(dst);
        while (n) {
            ssize_t r = read(fd, p, n);
            if (r < 0 && errno == EINTR) continue;
            if (r <= 0) return false;
            p += r;
            n -= r;
        }
        return true;
    }

    static uint32_t crc(const uint8_t *p, size_t n, uint32_t previous = 0)
    {
        uint32_t c = ~previous;
        while (n--) {
            c ^= *p++;
            for (int j = 0; j < 8; j++)
                c = (c >> 1) ^ ((0u - (c & 1)) & 0xedb88320u);
        }
        return ~c;
    }

    static const char *prepare(uint32_t *w, size_t count, bool wide, size_t &changed)
    {
        if (w[0] != 0x07230203) return nullptr;
        const char *entry = nullptr;
        bool function = false;
        for (size_t i = 5; i < count;) {
            size_t n = w[i] >> 16;
            unsigned op = w[i] & 65535;
            if (!n || n > count-i) return nullptr;
            if (op == 54) function = true;
            if (op == 15) {
                if (function || entry || n < 4 || w[i+1] != 5) return nullptr;
                entry = reinterpret_cast<const char *>(w+i+3);
                auto end = static_cast<const char *>(memchr(entry, 0, (n-3)*4));
                if (!end || end == entry || end-entry > 255) return nullptr;
            }
            // Same OpTypeImage operands as RetypeStorageImages(R8, R32F).
            if (!function && wide && op == 25 && n >= 9 && w[i+7] == 2 && w[i+8] == 15) {
                w[i+8] = 3;
                ++changed;
            }
            i += n;
        }
        return function ? entry : nullptr;
    }

public:
    ShaderPack() = default;
    ShaderPack(const ShaderPack &) = delete;
    ShaderPack &operator=(const ShaderPack &) = delete;
    ~ShaderPack() { if (fd >= 0) close(fd); }
    uint64_t bytes = 0;

    bool verify(const char *path = "/data/ps5-lsfg/lsfg.pack")
    {
        if (fd >= 0) return false;
        fd = open(path, O_RDONLY);
        struct stat st{};
        uint8_t h[96];
        if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size < 696 ||
            st.st_size > (16 << 20) || !exact(h, sizeof h) || !exact(rows, sizeof rows))
            return false;
        bytes = uint64_t(st.st_size);
        if (memcmp(h, "HXLSFG01", 8) || le(h+8) != (96 | 24u << 16) ||
            h[12] != 3 || h[13] || h[14] < 1 || h[14] > 3 || h[15] ||
            le(h+16) != 25 || le(h+20) != 1 || le(h+24) != bytes || le(h+28))
            return false;
        uint64_t end = sizeof h + sizeof rows;
        for (unsigned i = 0; i < 25; ++i) {
            auto r = rows[i];
            unsigned id = i < 2 ? i+255 : i+278;
            uint64_t words = le(r+12);
            if (le(r) != id || le(r+4) != id+49 || le(r+8) != end || le(r+20) ||
                words < 5 || words > 131072 || words > (bytes-end)/4)
                return false;
            end += 4*words;
        }
        if (end != bytes) return false;
        PackSha256 sha;
        uint8_t chunk[4096] = {};
        sha.update(h, 64);
        sha.update(chunk, 32);
        sha.update(reinterpret_cast<const uint8_t *>(rows), sizeof rows);
        for (size_t left = bytes-sizeof h-sizeof rows; left;) {
            size_t n = left < sizeof chunk ? left : sizeof chunk;
            if (!exact(chunk, n)) return false;
            sha.update(chunk, n);
            left -= n;
        }
        ready = sha.matches(h+64) && lseek(fd, sizeof h+sizeof rows, SEEK_SET) == 696;
        return ready;
    }

    // The sink owns its partial modules via RAII. It must copy the entry before returning.
    template<class Sink>
    bool stream(bool wide, size_t &changed, Sink create, ShaderScratch scratch = {malloc, free})
    {
        if (!ready) return false;
        ready = false;
        for (auto &r : rows) {
            size_t words = le(r+12), n = 4*words;
            auto p = static_cast<uint32_t *>(scratch.allocate(n));
            if (!p) return false;
            bool ok = exact(p, n) && crc(reinterpret_cast<uint8_t *>(p), n) == le(r+16);
            const char *entry = ok ? prepare(p, words, wide, changed) : nullptr;
            ok = entry && create(le(r), p, words, entry);
            scratch.release(p);
            if (!ok) return false;
        }
        return true;
    }
};

// Same fd and bounded shader scratch model as v1. Verification consumes
// every byte once, including shader structure and all four heap plans.
// Streaming rechecks each row against the verified in-memory table.
class ShaderPackV2 {
    ShaderPack file;
    v2::Row rows[33];
    v2::Section sections[5];
    bool ready = false;

    bool seek(uint32_t pos) { return lseek(file.fd, pos, SEEK_SET) == off_t(pos); }

    // prepare() has already checked the instruction extents and compute entry.
    // Enforce the per-row storage format, including the two specializations.
    static bool profile(const uint32_t *code, const v2::Row &row)
    {
        unsigned id = row.logical;
        unsigned format = row.flags == 2 ? 11 : // Rgb10A2
                          id == 410 || id == 415 ? 7 : // Rg16f
                          id == 403 || id == 426 || id == 431 ? 9 : 4; // R16f or Rgba8
        bool storage = false;
        for (unsigned i = 5; i < row.words; i += code[i] >> 16) {
            unsigned n = code[i] >> 16, op = code[i] & 65535;
            if (op == 54 && n != 5) return false;
            if (op == 17 && (n != 2 || (code[i+1] != 1 && code[i+1] != 49 && code[i+1] != 50)))
                return false;
            if (op == 25) {
                if (n < 9) return false;
                if (code[i+7] == 2) {
                    if (code[i+8] != format) return false;
                    storage = true;
                }
            }
        }
        return storage;
    }

    template<class Sink>
    bool shaders(Sink create, PackSha256 *sha, ShaderScratch scratch = {malloc, free})
    {
        uint32_t crc = 0;
        for (const auto &r : rows) {
            size_t n = 4*r.words, changed = 0;
            auto code = static_cast<uint32_t *>(scratch.allocate(n));
            if (!code) return false;
            auto raw = reinterpret_cast<uint8_t *>(code);
            bool ok = file.exact(code, n) && ShaderPack::crc(raw, n) == r.crc;
            if (ok && sha) {
                sha->update(raw, n);
                crc = ShaderPack::crc(raw, n, crc);
            }
            auto entry = ok ? ShaderPack::prepare(code, r.words, false, changed) : nullptr;
            ok = entry && !strcmp(entry, "main") && code[1] >= 0x10000 && code[1] <= 0x10300 &&
                 code[3] && !code[4] && profile(code, r) &&
                 create(r.logical, r.flags, code, r.words, entry);
            scratch.release(code);
            if (!ok) return false;
        }
        return !sha || crc == sections[0].crc;
    }

    bool readGraph(unsigned i, v2::Plan &plan, PackSha256 *sha, uint8_t **keep = nullptr,
                   v2::Planner *scratch = nullptr)
    {
        auto &s = sections[i+1];
        auto data = static_cast<uint8_t *>(malloc(s.bytes));
        auto planner = scratch ? scratch : static_cast<v2::Planner *>(calloc(1, sizeof(v2::Planner)));
        bool ok = data && planner && file.exact(data, s.bytes) &&
                  ShaderPack::crc(data, s.bytes) == s.crc &&
                  planner->validate(data, s.bytes, v2::profiles[i], plan);
        if (ok && sha) sha->update(data, s.bytes);
        if (!scratch) free(planner);
        if (ok && keep) *keep = data; // Caller owns this exact validated snapshot.
        else free(data);
        return ok;
    }

public:
    uint64_t bytes = 0;

    bool verify(const char *path = "/data/ps5-lsfg/lsfg4.pack")
    {
        if (file.fd >= 0) return false;
        file.fd = open(path, O_RDONLY);
        struct stat st{};
        v2::Header h;
        v2::Directory dir;
        uint64_t end = sizeof h + sizeof rows + sizeof dir + sizeof sections;
        if (file.fd < 0 || fstat(file.fd, &st) || !S_ISREG(st.st_mode) ||
            st.st_size < off_t(end) || st.st_size > (16 << 20) || !file.exact(&h, sizeof h) ||
            !file.exact(rows, sizeof rows) || !file.exact(&dir, sizeof dir) ||
            !file.exact(sections, sizeof sections)) return false;
        bytes = uint64_t(st.st_size);
        if (memcmp(h.magic, "HXLSFG01", 8) || h.headerSize != 96 || h.rowSize != 24 ||
            h.major != 4 || h.minor || h.count != 33 || h.abi != 2 || h.bytes != bytes ||
            dir.count != 5 || dir.reserved) return false;
        for (unsigned i = 0; i < 5; ++i) {
            auto &s = sections[i];
            if (memcmp(s.tag, i ? "GRPH" : "SHDR", 4) || s.offset != end ||
                !s.bytes || s.bytes > bytes-end || (i && s.bytes > v2::maxGraph)) return false;
            end += s.bytes;
        }
        if (end != bytes) return false;
        end = sections[0].offset;
        for (unsigned i = 0; i < 33; ++i) {
            auto &r = rows[i];
            unsigned id = i == 32 ? 404 : 401+i;
            if (r.logical != id || r.resource != id || r.offset != end ||
                r.words < 5 || r.words > 131072 || r.flags != (i == 32 ? 2u : unsigned(i == 30)))
                return false;
            end += 4*r.words;
        }
        if (end != sections[1].offset) return false;

        PackSha256 sha;
        uint8_t zeros[32]{};
        sha.update(reinterpret_cast<const uint8_t *>(&h), 64);
        sha.update(zeros, 32);
        sha.update(reinterpret_cast<const uint8_t *>(rows), sizeof rows);
        sha.update(reinterpret_cast<const uint8_t *>(&dir), sizeof dir);
        sha.update(reinterpret_cast<const uint8_t *>(sections), sizeof sections);
        if (!shaders([](auto...) { return true; }, &sha)) return false;
        v2::Plan plan;
        for (unsigned i = 0; i < 4; ++i)
            if (!readGraph(i, plan, &sha)) return false;
        ready = sha.matches(h.digest);
        return ready;
    }

    bool graph(unsigned i, v2::Plan &plan, uint8_t **keep = nullptr, v2::Planner *scratch = nullptr)
    {
        return ready && i < 4 && seek(sections[i+1].offset) && readGraph(i, plan, nullptr, keep, scratch);
    }

    template<class Sink>
    bool stream(Sink create, ShaderScratch scratch = {malloc, free})
    {
        if (!ready) return false;
        ready = false;
        return seek(sections[0].offset) && shaders(create, nullptr, scratch);
    }
};
} // namespace lsfg
