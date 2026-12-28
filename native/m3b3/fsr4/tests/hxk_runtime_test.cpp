// SPDX-License-Identifier: GPL-3.0-only
#define HXK_HOST_TEST
#include "../helixsr_k_byof.inc"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>
// Run the production discovery loop against the supplied files, with optional LS1 availability.
#define F4L(...) ((void)0)
#define HXK_LS1_PACK "test"
#define HXK_LS1_FLAG "test"
static bool hxk_native_4k, hxk_rg16, hxk_tiled, hxk_ls1_ready, ls1_ok;
static int hxk_ls1;
static unsigned hxk_present_mask, installed;
static uint32_t hxk_hybrid_bytes[2];
static const char *paths[2];
namespace ls1 { struct Pack { const char *verify(const char *) { return ls1_ok ? nullptr : "missing"; } }; }
static bool sw_on(const char *) { return hxk_ls1 != 0; }
static bool hxk_f4_bundle_path(char *path,size_t n,unsigned,unsigned lh,unsigned,unsigned oh,bool wave32) {
    if (oh!=1440 || lh==1440 || !wave32) return false;
    unsigned i=lh==1080;
    if (!(installed & (1u<<i)) || !paths[i]) return false;
    return (size_t)snprintf(path,n,"%s",paths[i])<n;
}
#include "probe.inc"

using VkDescriptorType = int;
enum { VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
       VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER };
#include "reflect.inc"
static void overflow() {
    for (unsigned op : {71u,25u,26u,28u,32u,59u}) {
        uint32_t w[5+65*8] = {0x07230203};
        const unsigned cap = op==26 || op==28 ? 32 : 64;
        for (unsigned i=0; i<=cap; ++i) {
            auto *a=w+5+8*i;
            a[0]=(8u<<16)|op;
            a[1]=i+1;
            a[2]=op==71 ? 33 : 0;
        }
        HxkStageMeta meta;
        assert(hxk_f4_reflect_spv(w,5+8*cap,&meta));
        assert(!hxk_f4_reflect_spv(w,5+8*(cap+1),&meta));
    }
}
struct Backend {
    uint32_t output=0;
    unsigned count=0, fail=33, uploads=0;
    bool allocate(const HxkHeader& h) { return h.layout.ow==2560 || h.layout.ow==3840; }
    bool upload(uint64_t,const uint8_t*,uint32_t n) { uploads+=n; return true; }
    bool compile(unsigned i,const uint8_t* p,uint32_t n) {
        HxkStageMeta meta;
        assert(hxk_f4_reflect_spv(reinterpret_cast<const uint32_t *>(p),n/4,&meta));
        assert(count++==i);
        if(i==32) output=hxk_hash(p,n);
        return i!=fail;
    }
};
static uint32_t read32(const uint8_t* p,unsigned i) {
    uint32_t x; memcpy(&x,p+4*i,4); return x;
}
static void exercise(const char *path) {
    hxk::Model m{};
    Backend b;
    HxkHeader header{};
    FILE *file=fopen(path,"rb");
    assert(file && fread(&header,1,sizeof header,file)==sizeof header);
    fclose(file);
    const bool large=header.oh==2160;
    if (!large && (header.flags & HXK_WAVE32)) paths[header.lh==1080]=path;
    const uint64_t budget=(large?410ull:208ull)<<20;
    const uint64_t keep=80ull<<20;
    assert(hxk::large_pool_ok(budget,budget,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget-1,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep-1,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,true,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,false,false));
    if(large) assert(!hxk::load(m,path,b,320ull<<20,8192));
    assert(!hxk::load(m,path,b,budget,4096));
    assert(!hxk::load(m,path,b,190ull<<20,8192));
    assert(!b.count && !b.uploads);
    assert(hxk::load(m,path,b,budget,8192));
    assert(m.ready && b.count==33 && b.uploads && f4_stream_peak==3619700);
    assert(hxk::f4_bytes(m.h,true)-hxk::f4_bytes(m.h)==16ull*header.ow*header.oh);
    assert(((hxk::f4_bytes(m.h,true)+(16ull<<20)+0x1fffffull)&~0x1fffffull)==((large?538ull:264ull)<<20));
    assert(hxk::minimum(m.h,true)==(large?545736456:259990792));
    assert(((hxk::f4_bytes(m.h)+(16ull<<20)+0x1fffffull)&~0x1fffffull)==budget);
    // Unknown exposure shaders keep the buffers of the capture.
    auto other=m.h; other.part[3].hash^=1;
    assert(hxk::f4_bytes(other)-hxk::f4_bytes(m.h)==2*(8294400ull-65536));
    // Tiled images 82..86: whole 64 KiB tiles, 2 MiB sizes, plus one alignment gap.
    assert(hxk::tiled_bytes(7680,4320,2)==67108864 && hxk::tiled_bytes(3840,2160,8)==67108864);
    assert(hxk::tiled_bytes(7680,4320,4)==134217728 && hxk::tiled_bytes(960,544,8)==6291456);
    assert(hxk::f4_bytes(m.h,false,true)-hxk::f4_bytes(m.h)==(large?7225344u:10092544u));
    assert(((hxk::f4_bytes(m.h,false,true)+(16ull<<20)+0x1fffffull)&~0x1fffffull)==((large?418ull:218ull)<<20));
    assert(b.output == header.part[34].hash);
    if (header.oh == 1440) {
        assert(header.lh == 720 || header.lh == 1080);
        if ((header.flags & (HXK_WAVE32 | HXK_FLAG_RO_WEIGHTS | HXK_NT)) == (HXK_WAVE32 | HXK_FLAG_RO_WEIGHTS))
            assert(b.output == (header.lh == 720 ? 0xaf4051b6u : 0x6181f157u));
        const auto mid = 8ull * header.ow * header.oh;
        const auto scratch = hxk::f4_bytes(m.h, false) + mid;
        const auto pool = (scratch + (16ull<<20) + 0x1fffffull) & ~0x1fffffull;
        assert(mid == 29491200 && scratch == 230501640 && pool == (236ull<<20));
        assert((410ull<<20) - pool == (174ull<<20));
        assert(mid == HXK_MID_BYTES && HXK_LS1_BYTES == 44237056u);
        assert(((scratch + HXK_LS1_BYTES + (16ull<<20) + 0x1fffffull) & ~0x1fffffull) == (280ull<<20));
    }
    hxk::Frame f{};
    assert(!hxk::frame(m,f,0,1,0,0));
    assert(!hxk::frame(m,f,0,0,1,0));
    for(unsigned n=0;n<480;n++) {
        unsigned since=n%103;
        assert(hxk::frame(m,f,n,since,0.25f,-0.25f));
        assert(f.expose==(n%2==0) && f.phase==since%8);
        assert(f.input[0]==(since?81u:80u) && f.output[0]==f.input[0]);
        assert(f.input[5]==f.output[5] && f.output[5]!=f.output[9] && f.output[6]!=f.output[7]);
        assert(read32(f.ubo[3],8)==!since && read32(f.par+11*256,8)==!since);
        assert(read32(f.ubo[3],6)==0x3e800000 && read32(f.par+11*256,4)==0xbe800000);
        for(unsigned i=3;i<=7;i++)
            assert(read32(f.par+256*i,44)==m.h.layout.shift[(i<=5?i:10-i)-3][since%8][2]);
    }
    Backend bad;
    bad.fail=32;
    assert(!hxk::load(m,path,bad,budget,8192) && !m.ready);
    assert(!hxk::frame(m,f,0,0,0,0));
    printf("PASS state=%zu frame=%zu uploads=%u peak=%zu\n",sizeof(m),sizeof(f),b.uploads,f4_stream_peak);
}
int main(int argc,char** argv) {
    overflow();
    assert(argc>1);
    for(int i=1;i<argc;++i) exercise(argv[i]);
    const unsigned available=(paths[0]?1u:0u)|(paths[1]?2u:0u);
    for(installed=0;installed<4;++installed)
    for(int finish=0;finish<3;++finish) {
        hxk_ls1=finish!=0;
        ls1_ok=finish==2;
        hxk_rg16=true; // Hybrid still uses R16F
        hxk_f4_probe(8192);
        unsigned mask=installed & available;
        assert(hxk_input_mask()==mask && hxk_ls1_ready==(mask && ls1_ok));
        for(int i=0;i<2;++i) {
            bool present=(mask & (1u<<i))!=0;
            assert(g_hxk_pairs[i].present==present);
            assert(hxk_hybrid_bytes[i]==(present ? 230501640u+(ls1_ok?HXK_LS1_BYTES:0u) : 0u));
        }
    }
    installed=3;
    hxk_f4_probe(4096);
    assert(!hxk_input_mask() && !hxk_hybrid_bytes[0] && !hxk_hybrid_bytes[1]);
    if (available==3) {
        paths[1]=paths[0]; // 720p file at the 1080p path
        hxk_f4_probe(8192);
        assert(hxk_input_mask()==1 && !hxk_hybrid_bytes[1]);
    }
}
