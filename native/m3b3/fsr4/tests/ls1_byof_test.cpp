// SPDX-License-Identifier: GPL-3.0-only
// ls1_byof.h against synthetic packs (tools/helixsr-byof/test_pack_ls1.py) and, when given, the user's own.
#include "../ls1_byof.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
static int allocations, fail_at = -1;
static size_t largest;
static void *scratch(size_t n)
{
    largest = n > largest ? n : largest;
    return allocations++ == fail_at ? nullptr : malloc(n);
}
static auto descriptors()
{
    return std::distance(fs::directory_iterator("/proc/self/fd"), fs::directory_iterator());
}

static void good(const fs::path &path, bool synthetic)
{
    ls1::Pack p;
    uint32_t n = 0;
    assert(!p.load(2, &n));
    allocations = 0;
    fail_at = -1;
    assert(!p.verify(path.c_str(), scratch) && allocations == 5 && largest <= 4u * ls1::WORDS_MAX);
    assert(p.verify(path.c_str())); // one file per reader
    assert(!p.load(5, &n) && !p.load(~0u, &n));
    for (uint32_t s : {4u, 0u, 2u, 2u, 1u, 3u}) // any order, repeated: a rebuild
    {
        uint32_t *const code = p.load(s, &n);
        assert(code && n >= 6 && code[0] == 0x07230203u && ls1::spirv_ok(code, n));
        if (synthetic) assert(code[2] == s);
        free(code);
    }
    for (int i = 0; i < 5; i++)
    {
        ls1::Pack q;
        allocations = 0;
        fail_at = i;
        assert(q.verify(path.c_str(), scratch) && allocations == i + 1 && !q.load(0, &n));
    }
    allocations = fail_at = 0;
    assert(!p.load(1, &n, scratch));
    fail_at = -1;
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    // FIPS 180-4 vectors: one block, two blocks, and the padding edge at 64 bytes.
    const struct { const char *text; uint8_t head[4]; } sha[] = {
        {"abc", {0xba, 0x78, 0x16, 0xbf}},
        {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", {0x24, 0x8d, 0x6a, 0x61}}};
    static const uint8_t abc[32] = {0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
                                    0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    static const uint8_t two[32] = {0x24,0x8d,0x6a,0x61,0xd2,0x06,0x38,0xb8,0xe5,0xc0,0x26,0x93,0x0c,0x3e,0x60,0x39,
                                    0xa3,0x3c,0xe4,0x59,0x64,0xff,0x21,0x67,0xf6,0xec,0xed,0xd4,0x19,0xdb,0x06,0xc1};
    for (int i = 0; i < 2; i++)
    {
        ls1::Sha256 h;
        for (const char *c = sha[i].text; *c; c++) h.update(c, 1);
        assert(h.matches(i ? two : abc));
        ls1::Sha256 other;
        other.update(sha[i].text, 3);
        assert(other.matches(two) == false);
    }
    assert(ls1::crc32(reinterpret_cast<const uint8_t *>("123456789"), 9) == 0xcbf43926u);

    const fs::path dir(argv[1]), ok = dir / "good";
    const auto before = descriptors();
    good(ok, true);
    int bad = 0;
    for (const auto &f : fs::directory_iterator(dir))
    {
        if (f.path() == ok) continue;
        ls1::Pack p;
        uint32_t n = 0;
        const char *const why = p.verify(f.path().c_str());
        if (!why) { fprintf(stderr, "accepted %s\n", f.path().c_str()); return 1; }
        assert(!p.load(2, &n));
        ++bad;
    }
    assert(bad >= 40);
    assert(ls1::Pack().verify((dir / "missing").c_str()) && ls1::Pack().verify(dir.c_str()));
    {
        // Changed between verify() and load(): refused, not used.
        const fs::path moved = dir / "changed";
        fs::copy_file(ok, moved);
        ls1::Pack p;
        uint32_t n = 0;
        assert(!p.verify(moved.c_str()));
        FILE *const f = fopen(moved.c_str(), "r+b");
        assert(f && !fseek(f, -9, SEEK_END) && fputc(0x55, f) == 0x55 && !fclose(f));
        assert(!p.load(4, &n));
        uint32_t *const first = p.load(0, &n);
        assert(first);
        free(first);
        fs::resize_file(moved, 300);
        assert(!p.load(0, &n));
    }
    {
        // Every single-bit change in the header and table is caught.
        const fs::path flip = dir / "flip";
        fs::copy_file(ok, flip);
        for (int i = 0; i < 216 * 8; i++)
        {
            FILE *const f = fopen(flip.c_str(), "r+b");
            const auto toggle = [&] {
                fseek(f, i / 8, SEEK_SET);
                const int c = fgetc(f);
                fseek(f, i / 8, SEEK_SET);
                fputc(c ^ 1 << i % 8, f);
                fflush(f);
            };
            toggle();
            assert(ls1::Pack().verify(flip.c_str()));
            toggle();
            fclose(f);
        }
        assert(!ls1::Pack().verify(flip.c_str()));
    }
    assert(descriptors() == before);
    printf("HXLS1001 PASS: 5 shaders, %d corrupt packs, 1728 bit flips, allocation failures, changed file, no fd leaks\n", bad);
    if (argc == 3)
    {
        good(argv[2], false);
        puts("External HXLS1001 verify and load PASS");
    }
}
