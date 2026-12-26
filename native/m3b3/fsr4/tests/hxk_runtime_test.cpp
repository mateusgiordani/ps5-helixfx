// SPDX-License-Identifier: GPL-3.0-only
#define HXK_HOST_TEST
#include "../helixsr_k_byof.inc"
#include <assert.h>
#include <stdio.h>
struct Backend {
    unsigned count=0, fail=33, uploads=0;
    bool allocate(const HxkLayout& l) { return l.ow==2560 || l.ow==3840; }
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
    const uint64_t budget=(large?426ull:224ull)<<20;
    const uint64_t keep=80ull<<20;
    assert(hxk::large_pool_ok(budget,budget,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget-1,budget+keep,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep-1,keep,false,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,true,true));
    assert(!hxk::large_pool_ok(budget,budget,budget+keep,keep,false,false));
    if(large) assert(!hxk::load(m,argv[1],b,320ull<<20,8192));
    assert(!hxk::load(m,argv[1],b,budget,4096));
    assert(!hxk::load(m,argv[1],b,200ull<<20,8192));
    assert(!b.count && !b.uploads);
    assert(hxk::load(m,argv[1],b,budget,8192));
    assert(m.ready && b.count==33 && b.uploads && f4_stream_peak==3619700);
    assert(hxk::f4_bytes(m.h.layout,true)-hxk::f4_bytes(m.h.layout)==16ull*header.ow*header.oh);
    assert(((hxk::f4_bytes(m.h.layout,true)+(16ull<<20)+0x1fffffull)&~0x1fffffull)==((large?554ull:280ull)<<20));
    assert(hxk::minimum(m.h.layout,true)==(large?562194184:276448520));
    assert(((hxk::f4_bytes(m.h.layout)+(16ull<<20)+0x1fffffull)&~0x1fffffull)==budget);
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
