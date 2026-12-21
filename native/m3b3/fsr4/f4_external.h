// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Offsets are compiled from the same local F8 as the two packs. No file
// supplied counts or offsets influence allocation or address arithmetic.
struct F4PackHeader
{
    char magic[8];
    uint32_t version, family;
    uint64_t bytes, checksum;
};
static_assert(sizeof(F4PackHeader) == 32, "F4 pack ABI");
static const uint32_t f4_ext_bytes[] = {F4_PACK_0_SIZE, F4_PACK_1_SIZE};
static const uint64_t f4_ext_sum[] = {F4_PACK_0_HASH, F4_PACK_1_HASH};
static const char *const f4_ext_path[] = {
    HX_BYOF_DIR "/fsr4-f8-lite.f4bin", HX_BYOF_DIR "/fsr4-f8-full.f4bin"};
static f4_stream f4_ext_file; /* the pack a chain is built from, read in parts */
static unsigned f4_ext_family = 2;
static bool f4_ext_found[2];

static void f4_ext_release()
{
    f4_stream_close(&f4_ext_file);
    f4_ext_family = 2;
}

static bool f4_ext_read(unsigned family, bool load)
{
    if (family > 1) return false;
    if (load) f4_ext_release();
    f4_stream f = {};
    F4PackHeader h = {};
    const size_t bytes = f4_ext_bytes[family];
    bool ok = f4_stream_open(&f, f4_ext_path[family]) && f.size == sizeof(h) + bytes &&
              f4_stream_read(&f, 0, &h, sizeof(h)) && !memcmp(h.magic, "F4PS5B01", 8) &&
              h.version == 1 && h.family == family && h.bytes == bytes && h.checksum == f4_ext_sum[family];
    if (ok && load)
    {
        uint64_t sum = 14695981039346656037ull;
        ok = f4_stream_read(&f, sizeof(h), nullptr, bytes, &sum) && sum == f4_ext_sum[family];
        if (ok)
        {
            f4_ext_file = f;
            f4_ext_family = family;
            return true;
        }
    }
    f4_stream_close(&f);
    return ok;
}

/* where a kernel or a weight buffer is in the open pack (0: not in it) */
static uint64_t f4_ext_at(const void *key, size_t size)
{
    if (!key || f4_ext_family > 1 || !f4_ext_file.fd1 || !size) return 0;
    const unsigned offset = static_cast<const uint32_t *>(key)[f4_ext_family];
    if (offset < sizeof(F4PackHeader) || (offset & 15u)) return 0;
    const size_t pos = offset - sizeof(F4PackHeader);
    const size_t bytes = f4_ext_bytes[f4_ext_family];
    if (pos > bytes || size > bytes - pos) return 0;
    return offset;
}
/* valid until the next call */
static const uint32_t *f4_ext_data(const void *key, size_t size)
{
    const uint64_t at = f4_ext_at(key, size);
    return at ? reinterpret_cast<const uint32_t *>(f4_stream_part(&f4_ext_file, at, size)) : nullptr;
}
static bool f4_ext_copy(const void *key, void *dst, size_t size)
{
    const uint64_t at = f4_ext_at(key, size);
    return at && f4_stream_read(&f4_ext_file, at, dst, size);
}

static bool f4_ext_available(unsigned family)
{
    return family < 2 && __atomic_load_n(&f4_ext_found[family], __ATOMIC_ACQUIRE);
}
