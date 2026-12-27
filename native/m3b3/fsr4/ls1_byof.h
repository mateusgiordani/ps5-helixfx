// SPDX-License-Identifier: GPL-3.0-only
// Reader of HXLS1001, the user's own LS1 Performance shaders (sharpness 0..4) as SPIR-V.
// tools/helixsr-byof/pack_ls1.py builds the file offline and documents its layout. Nothing of LS1 is in this
// source or in the payload. SHA-256 and CRC32 detect damage, they do not authenticate GPU code.
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace ls1 {
static constexpr uint32_t PACK_MAX = 4u << 20, WORDS_MAX = 131072u, SHARPNESS = 5u;

struct Header {
    char magic[8];
    uint16_t header, row, family, minor;
    uint32_t count, abi;
    uint64_t bytes;
    uint8_t source[32], digest[32];
};
struct Row { uint32_t sharpness, resource, offset, words, crc, flags; };
static_assert(sizeof(Header) == 96 && sizeof(Row) == 24, "HXLS1001 ABI");

class Sha256 {
    uint32_t s[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint8_t block[64];
    uint64_t bytes = 0;

    static uint32_t rotr(uint32_t x, unsigned n) { return x >> n | x << (32 - n); }
    static uint32_t be(const uint8_t *p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    void compress()
    {
        static constexpr uint32_t k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        uint32_t w[64], v[8];
        for (unsigned i = 0; i < 16; i++) w[i] = be(block + 4 * i);
        for (unsigned i = 16; i < 64; i++)
            w[i] = w[i - 16] + w[i - 7] + (rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ w[i - 15] >> 3) +
                   (rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ w[i - 2] >> 10);
        memcpy(v, s, sizeof v);
        for (unsigned i = 0; i < 64; i++)
        {
            const uint32_t a = v[0], e = v[4];
            const uint32_t t = v[7] + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & v[5]) ^ (~e & v[6])) + k[i] + w[i];
            const uint32_t u = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & v[1]) ^ (a & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 28);
            v[4] += t;
            v[0] = t + u;
        }
        for (unsigned i = 0; i < 8; i++) s[i] += v[i];
    }

public:
    void update(const void *data, size_t n)
    {
        const uint8_t *p = static_cast<const uint8_t *>(data);
        while (n)
        {
            const size_t used = bytes % 64, take = n < 64 - used ? n : 64 - used;
            memcpy(block + used, p, take);
            p += take; n -= take; bytes += take;
            if (bytes % 64 == 0) compress();
        }
    }
    bool matches(const uint8_t *digest)
    {
        uint8_t pad[72] = {0x80};
        const uint64_t bits = bytes * 8;
        const size_t used = bytes % 64, n = used < 56 ? 56 - used : 120 - used;
        for (unsigned i = 0; i < 8; i++) pad[n + i] = uint8_t(bits >> (56 - 8 * i));
        update(pad, n + 8);
        for (unsigned i = 0; i < 8; i++)
            if (be(digest + 4 * i) != s[i]) return false;
        return true;
    }
};

inline uint32_t crc32(const uint8_t *p, size_t n)
{
    uint32_t c = ~0u;
    while (n--)
    {
        c ^= *p++;
        for (unsigned i = 0; i < 8; i++) c = c >> 1 ^ ((0u - (c & 1u)) & 0xedb88320u);
    }
    return ~c;
}

/* Instruction extents, and the one interface the runtime binds: compute entry "main", 16x16x1, no extension or push
 * constant, set 0 with 0 a uniform block, 1 a combined image sampler and 2 a 2D R16F storage image. The same rules
 * as pack_ls1.py shader(). */
inline bool spirv_ok(const uint32_t *w, uint32_t n)
{
    if (n < 6 || n > WORDS_MAX || w[0] != 0x07230203u || w[1] < 0x10000u || w[1] > 0x10300u || !w[3] || w[4]) return false;
    uint32_t entry = 0, local = 0, slot[3] = {};
    bool function = false;
    for (uint32_t i = 5; i < n;)
    {
        const uint32_t op = w[i] & 65535u, len = w[i] >> 16, *const a = w + i + 1;
        if (!len || len > n - i) return false;
        if (op == 10) return false; /* OpExtension */
        if (op == 17 && (len != 2 || (a[0] != 1 && a[0] != 49 && a[0] != 50))) return false;
        if (op == 15)
        {
            if (entry || len < 5 || a[0] != 5 || !a[1] || a[2] != 0x6e69616du || a[3]) return false;
            entry = a[1];
        }
        if (op == 16)
        {
            if (local || len != 6 || !a[0] || a[1] != 17 || a[2] != 16 || a[3] != 16 || a[4] != 1) return false;
            local = a[0];
        }
        if (op == 71 && len >= 3)
        {
            if (a[1] == 3) return false; /* BufferBlock */
            if (a[1] == 33)
            {
                if (len != 4 || a[2] > 2 || slot[a[2]] || !a[0]) return false;
                slot[a[2]] = a[0];
            }
            if (a[1] == 34 && (len != 4 || a[2])) return false;
        }
        if (op == 59 && (len < 4 || (a[2] > 2 && a[2] != 6 && a[2] != 7))) return false;
        if (op == 54)
        {
            if (len != 5) return false;
            function = true;
        }
        i += len;
    }
    if (!function || !entry || entry != local || !slot[0] || !slot[1] || !slot[2]) return false;
    /* extents are proven above. The operands of the instruction `op` whose word `at` is `id`, or null */
    const auto find = [&](uint32_t op, uint32_t at, uint32_t id, uint32_t min) -> const uint32_t * {
        for (uint32_t i = 5; i < n; i += w[i] >> 16)
            if ((w[i] & 65535u) == op && w[i] >> 16 >= min && w[i + at] == id) return w + i + 1;
        return nullptr;
    };
    static constexpr uint32_t storage[3] = {2, 0, 0}, kind[3] = {30, 27, 25};
    for (uint32_t s = 0; s < 3; s++)
    {
        bool set = false;
        for (uint32_t i = 5; i < n; i += w[i] >> 16)
            set |= w[i] == (4u << 16 | 71u) && w[i + 1] == slot[s] && w[i + 2] == 34;
        const uint32_t *const var = find(59, 2, slot[s], 4);
        const uint32_t *const ptr = var && var[2] == storage[s] ? find(32, 1, var[0], 4) : nullptr;
        const uint32_t *const type = ptr ? find(kind[s], 1, ptr[2], s == 2 ? 9 : 2) : nullptr;
        if (!set || !type || (s == 2 && (type[2] != 1 || type[6] != 2 || type[7] != 9))) return false;
    }
    return true;
}

/* verify() reads every byte once and checks all five shaders. load() reads one again on the same file and checks it
 * against the verified table, so a file changed in between is refused. One shader is in memory at a time. */
class Pack {
    int fd = -1;
    Row rows[SHARPNESS];
    bool ready = false;

    bool exact(void *dst, size_t n)
    {
        uint8_t *p = static_cast<uint8_t *>(dst);
        while (n)
        {
            const ssize_t k = read(fd, p, n);
            if (k < 0 && errno == EINTR) continue;
            if (k <= 0) return false;
            p += k; n -= size_t(k);
        }
        return true;
    }
    uint32_t *shader(const Row &r, Sha256 *sha, void *(*allocate)(size_t))
    {
        const size_t n = size_t(r.words) * 4;
        uint32_t *const code = static_cast<uint32_t *>(allocate(n));
        if (!code) return nullptr;
        const bool ok = exact(code, n) && crc32(reinterpret_cast<const uint8_t *>(code), n) == r.crc && spirv_ok(code, r.words);
        if (ok && sha) sha->update(code, n);
        if (ok) return code;
        free(code);
        return nullptr;
    }

public:
    Pack() = default;
    Pack(const Pack &) = delete;
    Pack &operator=(const Pack &) = delete;
    ~Pack() { if (fd >= 0) close(fd); }

    /* null: the pack is good. Else why it is not */
    const char *verify(const char *path, void *(*allocate)(size_t) = malloc)
    {
        if (fd >= 0) return "already open";
        fd = open(path, O_RDONLY);
        if (fd < 0) return "missing or unreadable";
        struct stat st = {};
        Header h;
        uint64_t end = sizeof h + sizeof rows;
        if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= off_t(end) || st.st_size > off_t(PACK_MAX))
            return "invalid size";
        if (!exact(&h, sizeof h) || !exact(rows, sizeof rows)) return "read error";
        if (memcmp(h.magic, "HXLS1001", 8) || h.header != sizeof h || h.row != sizeof(Row) || h.family != 1 || h.minor ||
            h.count != SHARPNESS || h.abi != 1 || h.bytes != uint64_t(st.st_size))
            return "not an HXLS1001 ABI 1 Performance pack";
        for (uint32_t i = 0; i < SHARPNESS; i++)
        {
            const Row &r = rows[i];
            if (r.sharpness != i || r.resource != 141u + i || r.offset != end || r.flags != 1u || r.words < 6u ||
                r.words > WORDS_MAX || r.words > (h.bytes - end) / 4u)
                return "invalid shader table";
            end += 4ull * r.words;
        }
        if (end != h.bytes) return "invalid shader table";
        Sha256 sha;
        static const uint8_t zero[32] = {};
        sha.update(&h, 64);
        sha.update(zero, sizeof zero);
        sha.update(rows, sizeof rows);
        for (const Row &r : rows)
        {
            uint32_t *const code = shader(r, &sha, allocate);
            if (!code) return "damaged or unsupported shader";
            free(code);
        }
        ready = sha.matches(h.digest);
        return ready ? nullptr : "SHA-256 mismatch";
    }

    /* the caller frees it. Null: not verified, or the file changed */
    uint32_t *load(uint32_t sharpness, uint32_t *words, void *(*allocate)(size_t) = malloc)
    {
        if (!ready || sharpness >= SHARPNESS || lseek(fd, off_t(rows[sharpness].offset), SEEK_SET) != off_t(rows[sharpness].offset))
            return nullptr;
        *words = rows[sharpness].words;
        return shader(rows[sharpness], nullptr, allocate);
    }
};
} // namespace ls1
