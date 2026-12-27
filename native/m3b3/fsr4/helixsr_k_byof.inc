// SPDX-License-Identifier: GPL-3.0-only
// Model K, HDR, inverse depth, low-res motion. The worker owns backend resources, cache lifecycle,
// pipeline layouts, descriptors and the frame ring. No static model data.
#pragma once
#include "hxk_bundle.h"
#include "f4_stream.h"
#ifndef HXK_HOST_TEST
#include "shader_cache.h"
#endif

namespace hxk {
struct Push { uint64_t offset[8]; uint32_t bytes[8]; };
static_assert(sizeof(Push)==96, "K push ABI");
struct Frame {
    uint8_t ubo[5][288], par[3328];
    unsigned input[8], output[11], phase;
    bool expose;
};
struct Model {
    HxkHeader h;
    uint8_t constants[4768];
    Push push[28];
    bool ready;
};
struct Stream {
    f4_stream file{};
    ~Stream() { f4_stream_close(&file); }
    const uint8_t* part(const HxkHeader& h, unsigned i) {
        const auto& s=h.part[i];
        auto p=f4_stream_part(&file,s.offset,s.size);
        return p && hxk_part_ok(&h,i,p,s.size) ? p : nullptr;
    }
};
inline bool spans(Model& m, const uint8_t* p) {
    for(unsigned s=0;s<28;s++) {
        const unsigned base=(s>=11 && s<24)?2:0;
        const uint64_t lo=m.h.layout.win[base], hi=m.h.layout.win[base+1];
        if(lo%256 || hi<=lo || hi-lo>(1ull<<27) || hi>m.h.layout.win[3]) return false;
        for(unsigned i=0;i<8;i++,p+=12) {
            uint64_t start;
            uint32_t n;
            memcpy(&start,p,8); memcpy(&n,p+8,4);
            if(!n) { if(i<3 || start) return false; }
            else if(start%4 || start<lo || start>=hi || n>hi-start) return false;
            m.push[s].offset[i]=n?start-lo:0;
            m.push[s].bytes[i]=n;
        }
    }
    return true;
}
// Lower bound only. Backend must charge actual device requirements, alignments,
// ring, pipelines and concurrent allocations independently of this preflight.
inline uint64_t minimum(const HxkHeader& h, bool rg16=false) {
    const auto& l=h.layout;
    return l.win[3]+2ull*hxk_expo_bytes(&h)+8+16ull*l.ow*l.oh+
           (rg16 ? 8ull : 4ull)*l.w84*l.h84+8ull*l.w86*l.h86;
}
// F4 also allocates a constant UBO. The generic replay backend does not.
// Tiled: ps5vk stores a colour attachment as 64 KiB tiles, each image padded and aligned to
// 2 MiB (ps5vk_image_storage). Roles 82..86 are allocated in a row, so one alignment gap.
inline uint64_t tiled_bytes(uint64_t w,uint64_t h,unsigned texel) {
    const uint64_t tw=texel==2?256:128, th=texel==8?64:128;
    return ((((w+tw-1)/tw)*((h+th-1)/th)<<16)+0x1fffffull)&~0x1fffffull;
}
inline uint64_t tiled_extra(const HxkLayout& l, bool rg16) {
    const unsigned t=rg16?4:2;
    return 2*(tiled_bytes(l.ow,l.oh,8)-8ull*l.ow*l.oh)+2*(tiled_bytes(l.w84,l.h84,t)-uint64_t(t)*l.w84*l.h84)+
           tiled_bytes(l.w86,l.h86,8)-8ull*l.w86*l.h86+(2ull<<20);
}
inline uint64_t f4_bytes(const HxkHeader& h, bool rg16=false, bool tiled=false) {
    return minimum(h,rg16)+2048u+(tiled?tiled_extra(h.layout,rg16):0u);
}
inline bool large_pool_ok(uint64_t need,uint64_t big,uint64_t sum,uint64_t keep,bool fg,bool selected) {
    return selected && !fg && need<=big && keep<=sum && need<=sum-keep;
}
// Backend compiles synchronously and copies each upload before returning.
// Discard the entire pending backend on failure, never update the live one.
template<class Backend>
bool load(Model& m, const char* path, Backend& b, uint64_t budget, unsigned extent) {
    m.ready=false;
    Stream stream;
    auto& f=stream.file;
    auto& h=m.h;
    if(!f4_stream_open(&f,path) || !f4_stream_read(&f,0,&h,sizeof(h)) ||
       !hxk_header_ok(&h,f.size) || extent<h.layout.w84 || minimum(h)>budget)
        return false;
    uint64_t checksum=14695981039346656037ull;
    if(!f4_stream_read(&f,0,nullptr,f.size,&checksum)) return false;
    auto p=stream.part(h,0);
    if(!p || h.part[0].size!=7456 || !spans(m,p+4768)) return false;
    memcpy(m.constants,p,sizeof(m.constants));
    p=stream.part(h,1);
    if(!p || h.part[1].size<4) return false;
    uint32_t items;
    memcpy(&items,p,4);
    const auto end=p+h.part[1].size;
    p+=4;
    if(!items || !b.allocate(h)) return false;
    while(items--) {
        if(end-p<12) return false;
        uint64_t off;
        uint32_t n;
        memcpy(&off,p,8); memcpy(&n,p+8,4); p+=12;
        if(!n || (off|n)%4 || n>end-p || off>=h.layout.win[3] ||
           n>h.layout.win[3]-off || !b.upload(off,p,n)) return false;
        p+=n;
    }
    if(p!=end) return false;
    for(unsigned i=0;i<33;i++) {
        p=stream.part(h,i+2);
        if(!p) return false;
#ifndef HXK_HOST_TEST
        __atomic_store_n(&f4sc_scope,1,__ATOMIC_RELEASE);
#endif
        bool ok=b.compile(i,p,h.part[i+2].size);
#ifndef HXK_HOST_TEST
        __atomic_store_n(&f4sc_scope,0,__ATOMIC_RELEASE);
#endif
        if(!ok) return false;
    }
    m.ready=f4_stream_same(&f);
    return m.ready;
}
inline void word(uint8_t* p,unsigned w,const void* v) { memcpy(p+4*w,v,4); }
// Parity follows the feature lifetime, not the phase. Caller advances both
// counters only after successful submission, restarting 'since' at reset.
inline bool frame(const Model& m,Frame& f,unsigned index,unsigned since,float x,float y) {
    if(!m.ready || since>index || !(x>=-0.5f && x<=0.5f && y>=-0.5f && y<=0.5f)) return false;
    const unsigned reset=!since, odd=index%2, e=reset?80u:81u;
    const unsigned in[8]={e,80,80,73,74,82+odd,1,86};
    const unsigned out[11]={e,80,1,73,74,82+odd,84+odd,85-odd,75,83-odd,86};
    memcpy(f.input,in,sizeof(in)); memcpy(f.output,out,sizeof(out));
    f.expose=!odd; f.phase=since%8;
    memcpy(f.ubo,m.constants,sizeof(f.ubo));
    memcpy(f.par,m.constants+sizeof(f.ubo),sizeof(f.par));
    word(f.ubo[3],6,&x); word(f.ubo[3],7,&y); word(f.ubo[3],8,&reset);
    x-=0.5f; y-=0.5f;
    auto dst=f.par+11*256;
    word(dst,4,&x); word(dst,5,&y); word(dst,8,&reset);
    for(unsigned i=3;i<=7;i++)
        for(unsigned j=0;j<3;j++) {
            uint32_t v=m.h.layout.shift[(i<=5?i:10-i)-3][f.phase][j];
            word(f.par+i*256,j==2?44:14+j,&v);
        }
    return true;
}
} // namespace hxk
