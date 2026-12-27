// SPDX-License-Identifier: GPL-3.0-only
#define HXK_HOST_TEST
#include "../helixsr_k_byof.inc"
#include <assert.h>
#include <stdio.h>
struct Backend {
    unsigned count=0, fail=33, uploads=0;
    bool allocate(const HxkHeader& h) { return h.layout.ow==2560 || h.layout.ow==3840; }
    bool upload(uint64_t,const uint8_t*,uint32_t n) { uploads+=n; return true; }
    bool compile(unsigned i,const uint8_t*,uint32_t) { assert(count++==i); return i!=fail; }
};
static uint32_t read32(const uint8_t* p,unsigned i) {
    uint32_t x; memcpy(&x,p+4*i,4); return x;
}
int main(int argc,char** argv) {
    assert(argc==2);
    hxk::Model m{};
    Backend b;
    HxkHeader header{};
    FILE *file=fopen(argv[1],"rb");
    assert(file && fread(&header,1,sizeof header,file)==sizeof header);
    fclose(file);
    const bool large=header.oh==2160;
    const uint64_t budget=(large?410ull:208ull)<<20;
    const uint64_t keep=80ull<<20;
    assert(hxk::large_pool_ok(budget,budget,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget-1,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep-1,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,true,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,false,false));
    if(large) assert(!hxk::load(m,argv[1],b,320ull<<20,8192));
    assert(!hxk::load(m,argv[1],b,budget,4096));
    assert(!hxk::load(m,argv[1],b,190ull<<20,8192));
    assert(!b.count && !b.uploads);
    assert(hxk::load(m,argv[1],b,budget,8192));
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
    if (header.lh == 720 && header.oh == 1440) {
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
    assert(!hxk::load(m,argv[1],bad,budget,8192) && !m.ready);
    assert(!hxk::frame(m,f,0,0,0,0));
    printf("PASS state=%zu frame=%zu uploads=%u peak=%zu\n",sizeof(m),sizeof(f),b.uploads,f4_stream_peak);
}
