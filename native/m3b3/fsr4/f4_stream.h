// SPDX-License-Identifier: GPL-3.0-only
// Model files (.hxbin, .f4bin) read in pieces: the checksum over the whole file first, then each part when it is
// needed, straight to where it goes. Before, the whole file (5 to 11 MB) stayed in host memory through every
// compile of a load; that block could be the compiler's freed 32 MiB stack, and the next compile then took another
// 64 MiB from the game (heap.cpp). The worker alone uses this.
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static size_t f4_stream_peak = 0; /* the largest part since the last time it was cleared */

static uint8_t f4_stream_chunk[64u * 1024u]; /* the kernel writes here, never into GPU-mapped memory itself */

struct f4_stream
{
    int fd1;        /* the descriptor + 1; 0 = closed (so that zeroed memory is a closed stream) */
    uint64_t size;  /* the file's, when it was opened */
    int64_t mtime, mtime_ns;
    uint8_t *part;  /* the last part f4_stream_part read */
    size_t part_cap;
    uint64_t blob_at, *prefix; /* checksum at each 64 KiB boundary of the verified blob */
};

static bool f4_read_exact(int fd, void *dst, size_t n)
{
    uint8_t *p = static_cast<uint8_t *>(dst);
    while (n > 0)
    {
        const ssize_t r = read(fd, p, n);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return false;
        p += r;
        n -= (size_t)r;
    }
    return true;
}
static void f4_stream_close(f4_stream *s)
{
    if (s->fd1)
        close(s->fd1 - 1);
    free(s->part);
    free(s->prefix);
    memset(s, 0, sizeof(*s));
}
static bool f4_stream_open(f4_stream *s, const char *path)
{
    f4_stream_close(s);
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return false;
    s->fd1 = fd + 1;
    struct stat st = {};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0)
    {
        f4_stream_close(s);
        return false;
    }
    s->size = (uint64_t)st.st_size;
    s->mtime = (int64_t)st.st_mtime;
    s->mtime_ns = st.st_mtim.tv_nsec;
    return true;
}
/* n bytes at `at`, to dst (null: only hashed), FNV-1a 64 over them in *fnv when given */
static bool f4_stream_read(f4_stream *s, uint64_t at, void *dst, size_t n, uint64_t *fnv = nullptr)
{
    if (!s->fd1 || at > s->size || n > s->size - at || lseek(s->fd1 - 1, (off_t)at, SEEK_SET) != (off_t)at)
        return false;
    size_t block = 0;
    if (fnv && !dst && n)
    {
        if (s->prefix || n != s->size - at)
            return false;
        s->blob_at = at;
        s->prefix = static_cast<uint64_t *>(malloc((2 + (n - 1) / sizeof(f4_stream_chunk)) * sizeof(uint64_t)));
        if (!s->prefix)
            return false;
        s->prefix[0] = *fnv;
    }
    uint8_t *out = static_cast<uint8_t *>(dst);
    while (n > 0)
    {
        const size_t c = n < sizeof(f4_stream_chunk) ? n : sizeof(f4_stream_chunk);
        if (!f4_read_exact(s->fd1 - 1, f4_stream_chunk, c))
            return false;
        if (fnv)
        {
            uint64_t h = *fnv;
            for (size_t i = 0; i < c; i++)
                h = (h ^ f4_stream_chunk[i]) * 1099511628211ull;
            *fnv = h;
            if (!dst)
                s->prefix[++block] = h;
        }
        if (out)
        {
            memcpy(out, f4_stream_chunk, c);
            out += c;
        }
        n -= c;
    }
    return true;
}
static bool f4_stream_same(const f4_stream *s);
/* a part in memory of our own, valid until the next call or the close */
static const uint8_t *f4_stream_part(f4_stream *s, uint64_t at, size_t n)
{
    if (!n || !s->fd1 || at > s->size || n > s->size - at)
        return nullptr;
    if (n > s->part_cap)
    {
        free(s->part);
        s->part_cap = 0;
        s->part = static_cast<uint8_t *>(malloc(n));
        if (!s->part)
            return nullptr;
        s->part_cap = n;
        if (n > f4_stream_peak)
            f4_stream_peak = n;
    }
    // Verify the bytes copied to the compiler even on same-time, same-size rewrites.
    // Hash full intersecting chunks using checkpoints from the original checksum pass.
    if (!s->prefix || at < s->blob_at)
        return nullptr;
    size_t i = (at - s->blob_at) / sizeof(f4_stream_chunk);
    uint64_t pos = s->blob_at + i * sizeof(f4_stream_chunk);
    if (lseek(s->fd1 - 1, (off_t)pos, SEEK_SET) != (off_t)pos)
        return nullptr;
    while (pos < at + n)
    {
        const size_t len = s->size - pos < sizeof(f4_stream_chunk) ? s->size - pos : sizeof(f4_stream_chunk);
        if (!f4_read_exact(s->fd1 - 1, f4_stream_chunk, len))
            return nullptr;
        uint64_t h = s->prefix[i];
        for (size_t k = 0; k < len; ++k)
            h = (h ^ f4_stream_chunk[k]) * 1099511628211ull;
        if (h != s->prefix[++i])
            return nullptr;
        const uint64_t lo = pos < at ? at : pos;
        const uint64_t hi = pos + len < at + n ? pos + len : at + n;
        memcpy(s->part + (lo - at), f4_stream_chunk + (lo - pos), hi - lo);
        pos += len;
    }
    return f4_stream_same(s) ? s->part : nullptr;
}
/* the checksum was taken before the parts were read: the file must still be the one it was taken of */
static bool f4_stream_same(const f4_stream *s)
{
    struct stat st = {};
    return s->fd1 && fstat(s->fd1 - 1, &st) == 0 && (uint64_t)st.st_size == s->size && (int64_t)st.st_mtime == s->mtime &&
           st.st_mtim.tv_nsec == s->mtime_ns;
}
