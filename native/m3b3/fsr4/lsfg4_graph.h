// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "lsfg4_abi.h"
#include <cstring>

namespace lsfg::v2 {
struct Plan {
    uint32_t persistent, transient;
    uint32_t offsets[maxImages], sizes[maxImages];
};
struct Lifetime {
    unsigned first = ~0u, last = 0;
    bool written = false;
    bool overlaps(const Lifetime &other) const {
        return first <= other.last && other.first <= last;
    }
};

template<class T> inline T record(const uint8_t *p, size_t i = 0)
{
    T value;
    memcpy(&value, p + i*sizeof(T), sizeof value);
    return value;
}

// Scratch for one graph. The reader allocates this off the worker stack.
class Planner {
    Image images[maxImages];
    Lifetime life[2][maxImages];
    bool history[maxImages];
    unsigned order[maxImages], placed[maxImages];

    bool conflicts(unsigned i, unsigned j) const
    {
        return life[0][i].overlaps(life[0][j]) || life[1][i].overlaps(life[1][j]);
    }

    bool layout(const Graph &g, Plan &out, bool packed = true)
    {
        // Place history in image order. For transient images use decreasing
        // size (ties by index), first fit against both inclusive timelines.
        unsigned count = 0;
        uint64_t base = 0;
        for (unsigned i = 0; i < g.images; ++i) {
            const auto &im = images[i];
            if (life[0][i].first == ~0u && life[1][i].first == ~0u) return false;
            if (im.role) continue;
            if (im.flags != (history[i] ? 3 : 0)) return false;
            if (history[i]) {
                if (im.offset != base) return false;
                out.offsets[i] = uint32_t(base);
                base += out.sizes[i];
            } else {
                unsigned n = count++;
                while (n && out.sizes[order[n-1]] < out.sizes[i]) {
                    order[n] = order[n-1];
                    --n;
                }
                order[n] = i;
            }
        }
        if (base > g.heap) return false;
        out.persistent = uint32_t(base);
        uint64_t peak = base;
        for (unsigned n = 0; n < count; ++n) {
            unsigned i = order[n];
            uint64_t start = base;
            for (unsigned k = 0; k < n; ++k) {
                unsigned j = placed[k];
                if (start + out.sizes[i] <= out.offsets[j]) break;
                uint64_t end = uint64_t(out.offsets[j]) + out.sizes[j];
                if (start < end && conflicts(i, j)) start = end;
            }
            if (start > UINT32_MAX || (packed && start != images[i].offset)) return false;
            out.offsets[i] = uint32_t(start);
            uint64_t end = start + out.sizes[i];
            if (end > peak) peak = end;
            unsigned k = n;
            while (k && out.offsets[placed[k-1]] > start) {
                placed[k] = placed[k-1];
                --k;
            }
            placed[k] = i;
        }
        if (peak > UINT32_MAX || (packed && peak != g.heap)) return false;
        out.transient = uint32_t(peak-base);
        return true;
    }

    // A transient name in GRPH is a reusable scratch target. Each storage
    // write defines a new value. Track its actual consumers before assigning
    // physical images, otherwise false WAW/WAR edges serialize the graph.
    struct Version {
        uint16_t first, last, image;
    } versions[maxPasses*maxBinds];
    uint16_t current[maxImages], source[maxImages];
    unsigned access[maxImages];

public:
    // Only on an already validated, privately owned snapshot. The pack's
    // offsets, serial levels and checksums are still checked unmodified.
    bool schedule(Graph &g, Plan &out, Pass *passes, Bind *binds)
    {
        const unsigned original = g.images;
        for (unsigned i=0; i<original; ++i) {
            source[i] = i;
            life[0][i] = life[1][i] = Lifetime{};
        }
        unsigned t = 0;
        for (unsigned state=0; state<2; ++state) {
            memset(current, 0xff, sizeof current);
            memset(access, 0, sizeof access);
            unsigned begin = t, count = 0, peak = 0;
            for (; t<g.passes && passes[t].list/2 == state; ++t) {
                auto &p = passes[t];
                // Generation is optional and always follows ALL shared work.
                unsigned after = p.list & 1 ? peak : 0;
                for (unsigned j=p.first; j<p.first+p.count; ++j) {
                    auto b = binds[j];
                    if (!b.kind) continue;
                    const auto i = b.image;
                    const bool fixed = history[i] || images[i].role;
                    unsigned dep = 0;
                    if (fixed) dep = b.kind == 2 ? access[i] : life[state][i].last;
                    else if (b.kind == 1) {
                        if (current[i] == UINT16_MAX) return false;
                        dep = versions[current[i]].first;
                    }
                    if (dep > after) after = dep;
                }
                p.level = after+1;
                if (p.level > peak) peak = p.level;
                for (unsigned j=p.first; j<p.first+p.count; ++j) {
                    auto &b = binds[j];
                    if (!b.kind) continue;
                    const auto i = b.image;
                    if (history[i] || images[i].role) {
                        if (p.level > access[i]) access[i] = p.level;
                        auto &l = life[state][i];
                        l.first = 0; // dedicated, last tracks most recent writer
                        if (b.kind == 2) l.last = p.level;
                    } else {
                        if (b.kind == 2) {
                            if (count >= maxPasses*maxBinds) return false;
                            current[i] = count++;
                            versions[current[i]] = {p.level,p.level,i};
                        }
                        auto &v = versions[current[i]];
                        if (p.level > v.last) v.last = p.level;
                        b.image = maxImages + current[i];
                    }
                }
            }
            // Reuse a view only for disjoint versions of the same image.
            // The enclosing lifetime is conservative across gaps.
            for (unsigned k=0; k<count; ++k) {
                auto &v = versions[k];
                unsigned i = v.image;
                while (i < g.images && (source[i] != v.image || life[state][i].overlaps({v.first,v.last,true}))) ++i;
                if (i == g.images) {
                    if (i == maxImages) return false;
                    ++g.images;
                    source[i] = v.image;
                    images[i] = images[v.image];
                    history[i] = false;
                    out.sizes[i] = out.sizes[v.image];
                    life[0][i] = life[1][i] = Lifetime{};
                }
                auto &l = life[state][i];
                if (v.first < l.first) l.first = v.first;
                if (v.last > l.last) l.last = v.last;
                v.image = i;
            }
            for (unsigned k=begin; k<t; ++k) {
                auto p = passes[k];
                for (unsigned j=p.first; j<p.first+p.count; ++j) {
                    auto &b = binds[j];
                    if (b.kind && b.image >= maxImages) b.image = versions[b.image-maxImages].image;
                }
                unsigned pos = k;
                while (pos > begin && passes[pos-1].level > p.level) {
                    passes[pos] = passes[pos-1];
                    --pos;
                }
                passes[pos] = p;
            }
        }
        if (!layout(g,out,false)) return false;
        g.heap = out.persistent + out.transient;
        return true;
    }
    const Image *scheduledImages() const { return images; }

    bool validate(const uint8_t *data, size_t bytes, Profile profile, Plan &out)
    {
        if (!data || bytes < sizeof(Graph) || bytes > maxGraph) return false;
        auto g = record<Graph>(data);
        if (g.width != profile.width || g.height != profile.height || g.scale != profile.scale ||
            g.states != 2 || g.images > maxImages || !g.passes || g.passes > 4*maxPasses ||
            g.binds > maxBinds*g.passes ||
            bytes != sizeof(Graph)+sizeof(Image)*g.images+sizeof(Pass)*g.passes+sizeof(Bind)*g.binds)
            return false;
        out = {};
        auto ims = data + sizeof(Graph);
        auto passes = ims + sizeof(Image)*g.images;
        auto binds = passes + sizeof(Pass)*g.passes;
        unsigned roles = 0;
        for (unsigned i = 0; i < g.images; ++i) {
            life[0][i] = life[1][i] = Lifetime{};
            history[i] = false;
            auto im = images[i] = record<Image>(ims, i);
            if (im.reserved || im.role > Added || im.format < RGBA8 || im.format > R16F ||
                !im.width || im.width > g.width || !im.height || im.height > g.height) return false;
            if (im.role) {
                if (im.format != RGBA8 || im.width != g.width || im.height != g.height ||
                    im.flags || im.bytes || im.offset || (roles & (1u << im.role))) return false;
                roles |= 1u << im.role;
            } else {
                // ps5vk_image_storage, linear, one mip/layer, 256-byte pitch.
                uint64_t pitch = (uint64_t(im.width)*(im.format == R16F ? 2 : 4)+255) & ~255ull;
                if (im.bytes != pitch*im.height) return false;
                out.sizes[i] = im.bytes;
            }
        }
        if (roles != 30) return false;
        // U = uniform, s = sampled, digit = storage format from Format.
        static constexpr const char *slots[32] = {
            "Us11111111","s111","ssss33","Usssssssssssssss1","sssssssss111","sss1111",
            "ssss1111","ssss1111","ssss1111","sssss2","sssssssss1111","ssss1111",
            "ssss1111","ssss1111","sssss2","s11","ss11","ssss11","ss1111","ssssss1111",
            "ssss1111","ssssssssss11","ss11","ss11","ss11","ssss33","ssss11",
            "sss11","ss11","ss11","ss33","ssss1111"
        };
        unsigned counts[4]{}, cursor = 0, last = 0;
        for (unsigned t = 0; t < g.passes; ++t) {
            auto p = record<Pass>(passes, t);
            if (p.list >= 4 || p.list < last || ++counts[p.list] > maxPasses ||
                p.row >= 32 || (p.row == 3) != bool(p.list & 1) ||
                !p.x || !p.y || p.x > g.width || p.y > g.height || p.level != t ||
                p.first != cursor || p.count > maxBinds || p.count != strlen(slots[p.row]) ||
                cursor+p.count > g.binds) return false;
            last = p.list;
            for (unsigned j = 0; j < p.count; ++j) {
                auto b = record<Bind>(binds, cursor++);
                char slot = slots[p.row][j];
                if (slot == 'U') {
                    if (b.kind || b.sampler || b.image != 65535) return false;
                    continue;
                }
                if (b.image >= g.images) return false;
                auto &im = images[b.image];
                auto &l = life[last/2][b.image];
                if (slot == 's') {
                    if (b.kind != 1 || (b.sampler != 1 && b.sampler != 2) ||
                        im.role == Added || im.role == Scratch) return false;
                    if (!l.written) history[b.image] = true;
                } else {
                    if (b.kind != 2 || b.sampler || im.format != slot-'0' ||
                        (l.first != ~0u && l.last == t) ||
                        im.role != (p.row == 3 ? Added : p.row == 0 && j == 2 ? Scratch : Work))
                        return false;
                    l.written = true;
                }
                if (l.first == ~0u) l.first = t;
                l.last = t;
            }
        }
        return counts[0] && counts[2] && counts[1] == 1 && counts[3] == 1 &&
               cursor == g.binds && layout(g, out);
    }
};
} // namespace lsfg::v2
