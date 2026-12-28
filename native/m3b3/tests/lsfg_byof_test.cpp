// SPDX-License-Identifier: GPL-3.0-only
#include "../fsr4/lsfg_byof.inc"
#include "lsfg_translate.h"
#include <fstream>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static std::vector<uint32_t> expected;
static int allocations, fail_alloc, live, created;
static void *scratch(size_t size)
{
    assert(size <= 512*1024);
    return allocations++ == fail_alloc ? nullptr : malloc(size);
}

struct Module {
    std::string name;
    explicit Module(const char *entry) : name(entry) { ++live; }
    ~Module() { --live; }
};

static bool load(const fs::path &path, int fail = -1, int fail_create = -1, bool wide = true)
{
    lsfg::ShaderPack pack;
    allocations = created = 0;
    fail_alloc = fail;
    if (!pack.verify(path.c_str())) return false;
    std::vector<std::unique_ptr<Module>> modules;
    size_t changed = 0;
    bool ok = pack.stream(wide, changed, [&](unsigned id, const uint32_t *p, size_t n, const char *entry) {
        assert(id == unsigned(created < 2 ? created+255 : created+278));
        assert(reinterpret_cast<uintptr_t>(p) % alignof(uint32_t) == 0);
        if (!wide) assert(std::equal(p, p+n, expected.begin(), expected.end()));
        assert(n >= 5 && p[0] == 0x07230203);
        for (size_t i = 5; i < n; i += p[i] >> 16)
            if ((p[i] & 65535) == 25) assert(p[i+8] == (wide ? 3u : 15u));
        if (created == fail_create) return false;
        ++created;
        modules.emplace_back(std::make_unique<Module>(entry));
        return true;
    }, {scratch, free});
    if (ok) {
        assert(created == 25 && live == 25 && changed == (wide ? 25 : 0));
        for (const auto &m : modules) assert(m->name == "fixture");
    }
    return ok;
}

static auto descriptors()
{
    return std::distance(fs::directory_iterator("/proc/self/fd"), fs::directory_iterator());
}

static void validV2(const fs::path &path)
{
    lsfg::ShaderPackV2 pack;
    assert(pack.verify(path.c_str()));
    assert(!pack.verify(path.c_str()));
    lsfg::v2::Plan plan;
    assert(!pack.graph(4, plan));
    constexpr unsigned expected[][2] = {
        {4016384,4433408}, {6749440,7663616}, {15352064,17289472}, {6822144,7746560}
    };
    for (unsigned i = 0; i < 4; ++i) {
        assert(pack.graph(i, plan));
        assert(plan.persistent == expected[i][0] && plan.transient == expected[i][1]);
        uint64_t sum = 0;
        for (unsigned j = 0; j < lsfg::v2::maxImages; ++j) {
            sum += plan.sizes[j];
            assert(uint64_t(plan.offsets[j])+plan.sizes[j] <= plan.persistent+plan.transient);
        }
        assert(sum > plan.persistent+plan.transient); // actually aliases
    }
    fail_alloc = -1;
    allocations = 0;
    unsigned index = 0;
    auto sink = [&](unsigned id, unsigned flags, const uint32_t *code, size_t n, const char *entry) {
        assert(id == (index == 32 ? 404 : 401+index));
        assert(flags == (index == 32 ? 2u : unsigned(index == 30)));
        assert(n <= 131072 && code[0] == 0x07230203 && !strcmp(entry, "main"));
        ++index;
        return true;
    };
    assert(pack.stream(sink, {scratch, free}) && index == 33 && allocations == 33);
    assert(!pack.stream(sink) && !pack.graph(0, plan));
}

static void testV2(const fs::path &dir, const fs::path &v1)
{
    auto before = descriptors();
    auto good = dir/"good";
    assert(!load(good) && !lsfg::ShaderPackV2().verify(v1.c_str()));
    validV2(good);
    unsigned bad = 0;
    for (const auto &f : fs::directory_iterator(dir)) {
        if (f.path() == good) continue;
        lsfg::ShaderPackV2 pack;
        if (pack.verify(f.path().c_str())) {
            fprintf(stderr, "accepted %s\n", f.path().c_str());
            abort();
        }
        assert(!pack.stream([](auto...) { return true; }));
        ++bad;
    }
    assert(bad >= 50);
    for (int i : {0, 16, 32}) {
        lsfg::ShaderPackV2 pack;
        assert(pack.verify(good.c_str()));
        fail_alloc = i;
        allocations = 0;
        assert(!pack.stream([](auto...) { return true; }, {scratch, free}));
        assert(allocations == i+1);
    }
    {
        lsfg::ShaderPackV2 pack;
        assert(pack.verify(good.c_str()));
        assert(!pack.stream([](auto...) { return false; }));
    }
    {
        lsfg::ShaderPackV2 pack;
        assert(pack.verify(good.c_str()));
        fs::resize_file(good, 976);
        assert(!pack.stream([](auto...) { return true; }));
    }
    assert(descriptors() == before);
    printf("ABI 2 PASS: 33 rows, 4 heap plans, %u corrupt packs, no fd leaks\n", bad);
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    fs::path dir(argv[1]), good = dir/"good";
    std::ifstream input(dir.parent_path()/"source", std::ios::binary);
    std::vector<uint8_t> original(std::istreambuf_iterator<char>{input}, {});
    expected = lsfg::AdoptSpirvModule(original);
    assert(lsfg::DescribeSpirv(expected).entry_point == "fixture");
    auto before = descriptors();
    assert(load(good) && load(good, -1, -1, false));
    assert(load(dir.parent_path()/"maximum"));
    assert(!load(dir/"missing"));
    int invalid = 0;
    for (const auto &file : fs::directory_iterator(dir)) {
        if (file.path() == good) continue;
        assert(!load(file.path()) && live == 0);
        if (file.path().filename() == "crc") assert(created == 24);
        if (file.path().filename() == "sha") assert(allocations == 0);
        ++invalid;
    }
    assert(invalid >= 19);
    for (int i = 0; i < 25; ++i) {
        assert(!load(good, i) && created == i && live == 0);
        assert(!load(good, -1, i) && created == i && live == 0);
    }
    assert(descriptors() == before);
    printf("HXLSFG01 PASS: 25 shaders (R8 and wide), %d corrupt packs, 50 injected failures, no fd leaks\n", invalid);
    testV2(dir.parent_path()/"v2", good);
    if (argc == 3) {
        validV2(argv[2]);
        puts("External ABI 2 verify, graph planning and stream PASS");
    }
}
