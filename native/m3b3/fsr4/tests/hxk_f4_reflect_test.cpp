// SPDX-License-Identifier: GPL-3.0-only
// Host ASan+UBSan test for Model K SPIR-V reflection (hxk_f4_reflect_spv) against all 33 stages of an HXPS5K01 bundle.
#include "../hxk_bundle.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

enum VkDescriptorType {
    VK_DESCRIPTOR_TYPE_SAMPLER = 0,
    VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE = 2,
    VK_DESCRIPTOR_TYPE_STORAGE_IMAGE = 3,
    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER = 6,
    VK_DESCRIPTOR_TYPE_STORAGE_BUFFER = 7,
};

struct HxkBinding {
    uint32_t binding;
    VkDescriptorType type;
    uint32_t count;
};
struct HxkStageMeta {
    HxkBinding b[24];
    uint32_t nb;
    bool has_push;
};

// Mirror the exact zero-heap reflection routine from helixsr_k_f4.inc
static bool hxk_f4_reflect_spv(const uint32_t *w, size_t n, HxkStageMeta *out)
{
    if (!w || !out || n < 5 || w[0] != 0x07230203u)
        return false;
    memset(out, 0, sizeof(*out));
    struct Pair { uint32_t k, v; };
    struct Tri  { uint32_t a, b, c; };
    Pair binds[64]; uint32_t nbinds = 0;
    Pair imgs[64];  uint32_t nimgs = 0;
    uint32_t samps[32]; uint32_t nsamps = 0;
    Tri arrs[32];   uint32_t narrs = 0;
    Tri ptrs[64];   uint32_t nptrs = 0;
    Tri vars[64];   uint32_t nvars = 0;
    uint32_t push = 0;
    auto find_pair = [](const Pair *a, uint32_t cnt, uint32_t key, uint32_t *val) -> bool {
        for (uint32_t i = 0; i < cnt; i++)
            if (a[i].k == key) { *val = a[i].v; return true; }
        return false;
    };
    auto find_const = [&](uint32_t id, uint32_t *val) -> bool {
        for (size_t pos = 5; pos < n;)
        {
            const uint32_t op = w[pos] & 0xffffu;
            const uint32_t ln = w[pos] >> 16;
            if (!ln || ln > n - pos) return false;
            if (op == 43u && ln >= 4u && w[pos + 2] == id) { *val = w[pos + 3]; return true; }
            pos += ln;
        }
        return false;
    };
    for (size_t pos = 5; pos < n;)
    {
        const uint32_t op = w[pos] & 0xffffu;
        const uint32_t ln = w[pos] >> 16;
        if (!ln || ln > n - pos) return false;
        const uint32_t *x = w + pos + 1;
        if (op == 71u && ln >= 4u && x[1] == 33u && nbinds < 64u) binds[nbinds++] = {x[0], x[2]};
        else if (op == 71u && ln >= 4u && x[1] == 34u && x[2] != 0u) return false;
        else if (op == 25u && ln >= 8u && nimgs < 64u) imgs[nimgs++] = {x[0], x[6]};
        else if (op == 26u && ln >= 2u && nsamps < 32u) samps[nsamps++] = x[0];
        else if (op == 28u && ln >= 4u && narrs < 32u) arrs[narrs++] = {x[0], x[1], x[2]};
        else if (op == 32u && ln >= 4u && (x[1] == 0u || x[1] == 2u || x[1] == 12u) && nptrs < 64u)
            ptrs[nptrs++] = {x[0], x[1], x[2]};
        else if (op == 59u && ln >= 4u)
        {
            if (x[2] == 9u) push = x[1];
            else if ((x[2] == 0u || x[2] == 2u || x[2] == 12u) && nvars < 64u) vars[nvars++] = {x[0], x[1], x[2]};
        }
        else if (push && ln >= 4u && (op == 61u || op == 65u || op == 66u || op == 83u)) out->has_push |= x[2] == push;
        else if (push && op == 57u)
            for (uint32_t i = 3; i + 1u < ln; i++) out->has_push |= x[i] == push;
        pos += ln;
    }
    for (uint32_t i = 0; i < nvars; i++)
    {
        uint32_t bnum = 0;
        if (!find_pair(binds, nbinds, vars[i].b, &bnum)) continue;
        if (out->nb >= 24u) return false;
        uint32_t t = 0;
        for (uint32_t p = 0; p < nptrs; p++)
            if (ptrs[p].a == vars[i].a) { t = ptrs[p].c; break; }
        VkDescriptorType dt = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        uint32_t cnt = 1;
        if (vars[i].c == 2u) dt = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (vars[i].c == 0u)
        {
            for (uint32_t a = 0; a < narrs; a++)
                if (arrs[a].a == t)
                {
                    uint32_t cval = 1;
                    if (!find_const(arrs[a].c, &cval) || cval == 0u) return false;
                    cnt = cval; t = arrs[a].b; break;
                }
            uint32_t sampled = 0;
            if (find_pair(imgs, nimgs, t, &sampled))
                dt = sampled == 2u ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            else
            {
                bool is_samp = false;
                for (uint32_t s = 0; s < nsamps; s++) if (samps[s] == t) { is_samp = true; break; }
                if (!is_samp) return false;
                dt = VK_DESCRIPTOR_TYPE_SAMPLER;
            }
        }
        out->b[out->nb++] = {bnum, dt, cnt};
    }
    if (out->has_push)
        for (uint32_t i = 0; i < out->nb; i++) if (out->b[i].binding == 32u) return false;
    for (uint32_t i = 1; i < out->nb; i++)
    {
        HxkBinding key = out->b[i];
        uint32_t j = i;
        while (j > 0 && out->b[j - 1].binding > key.binding) { out->b[j] = out->b[j - 1]; j--; }
        out->b[j] = key;
    }
    return true;
}

static bool has_binding(const HxkStageMeta &m, uint32_t b, VkDescriptorType t, uint32_t cnt = 1)
{
    for (uint32_t i = 0; i < m.nb; i++)
        if (m.b[i].binding == b && m.b[i].type == t && m.b[i].count == cnt)
            return true;
    return false;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    std::ifstream is(argv[1], std::ios::binary);
    std::vector<uint8_t> raw((std::istreambuf_iterator<char>(is)), {});
    assert(raw.size() >= sizeof(HxkHeader));
    HxkHeader h{};
    memcpy(&h, raw.data(), sizeof(h));
    assert(hxk_header_ok(&h, raw.size()));

    // Negative tests
    HxkStageMeta bad{};
    uint32_t bad_spv[5] = {0x12345678u, 0, 0, 1, 0};
    assert(!hxk_f4_reflect_spv(bad_spv, 5, &bad));
    assert(!hxk_f4_reflect_spv(nullptr, 5, &bad));

    for (unsigned k = 0; k < 33; k++)
    {
        const HxkPart &p = h.part[k + 2];
        assert(hxk_part_ok(&h, k + 2, raw.data() + p.offset, p.size));
        std::vector<uint32_t> words(p.size / 4);
        memcpy(words.data(), raw.data() + p.offset, p.size);
        HxkStageMeta m{};
        assert(hxk_f4_reflect_spv(words.data(), words.size(), &m));
        for (uint32_t i = 1; i < m.nb; i++)
            assert(m.b[i - 1].binding < m.b[i].binding);
        /* ps5vk puts the push block's descriptor at binding 32: no stage may have both. */
        assert(m.has_push == (k >= 5));
        assert(!m.has_push || !has_binding(m, 32, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
        if (k == 0) {
            assert(has_binding(m, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER));
            assert(has_binding(m, 32, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
            assert(has_binding(m, 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
        } else if (k == 1) {
            assert(has_binding(m, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER));
            assert(has_binding(m, 32, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            assert(has_binding(m, 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
        } else if (k == 2) {
            assert(has_binding(m, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER));
            assert(has_binding(m, 32, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            assert(has_binding(m, 64, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE));
        } else if (k == 3) {
            assert(has_binding(m, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER));
            for (uint32_t b = 32; b <= 39; b++) assert(has_binding(m, b, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
            assert(has_binding(m, 64, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            for (uint32_t b : {96u, 97u, 98u, 101u, 103u}) assert(has_binding(m, b, VK_DESCRIPTOR_TYPE_SAMPLER));
        } else if (k == 4) {
            assert(has_binding(m, 32, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
            assert(has_binding(m, 64, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE));
            assert(has_binding(m, 96, VK_DESCRIPTOR_TYPE_SAMPLER));
        } else if (k >= 5 && k <= 31) {
            assert(m.has_push);
            assert(has_binding(m, 12, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            const bool ro = (h.flags & HXK_FLAG_RO_WEIGHTS) && hxk_ro_part(k + 2);
            assert(has_binding(m, 14, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) == ro);
            if (k == 15) assert(has_binding(m, 13, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            assert(m.nb == 1u + (k == 15) + ro);
        } else if (k == 32) {
            assert(m.has_push);
            assert(has_binding(m, 0, VK_DESCRIPTOR_TYPE_SAMPLER, 2));
            for (uint32_t b = 1; b <= 7; b++) assert(has_binding(m, b, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE));
            for (uint32_t b = 8; b <= 11; b++) assert(has_binding(m, b, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE));
            assert(has_binding(m, 12, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER));
            assert(m.nb == 13);
        }
    }
    printf("HXK reflect PASS: all 33 stages verified cleanly\n");
    return 0;
}
