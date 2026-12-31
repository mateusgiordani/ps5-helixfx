// SPDX-License-Identifier: GPL-3.0-only
#include "../hxk_bundle.h"
#include <cassert>
#include <fstream>
#include <vector>
#include <iterator>

static void reject(HxkHeader bad){
    bad.hash=hxk_hash(&bad,offsetof(HxkHeader,hash));
    assert(!hxk_header_ok(&bad,bad.bytes));
}
int main(int argc,char **argv){
    static_assert(HXK_NT_STACK == 0x20);
    // Synthetic output module. Recompute its part hash after every edit so the
    // write-mask check itself has to reject the wrong history/final-write split.
    for(unsigned wave=0;wave<2;wave++) for(unsigned ro=0;ro<2;ro++){
        for(unsigned hint : {0u,unsigned(HXK_NT),unsigned(HXK_NT_STACK)}){
            HxkHeader h{};
            h.flags=HXK_MVLO|HXK_RG16F|wave|(ro<<4)|hint;
            uint32_t code[5+7*5]={0x07230203u,0x10000u,wave?0x4832u:0u,1,0};
            for(unsigned i=0;i<7;i++){
                code[5+i*5]=(5u<<16)|99;
                if(hint==HXK_NT || (hint==HXK_NT_STACK && i>=4)) code[9+i*5]=0x4000;
            }
            auto valid=[&]{
                h.part[34]={0,sizeof code,hxk_hash(code,sizeof code)};
                return hxk_part_ok(&h,34,code,sizeof code);
            };
            assert(valid());
            for(unsigned i=0;i<7;i++){
                code[9+i*5]^=0x4000; assert(!valid()); code[9+i*5]^=0x4000;
            }
        }
    }
    for(int f=1;f<argc;f++){
        std::ifstream is(argv[f],std::ios::binary);
        std::vector<char> b((std::istreambuf_iterator<char>(is)),{});
        HxkHeader h;
        assert(b.size()>=sizeof h);
        memcpy(&h,b.data(),sizeof h);
        assert(hxk_header_ok(&h,b.size()));
        assert(!hxk_header_ok(&h,b.size()-1));
        assert(!hxk_header_ok(nullptr,b.size()));
        assert(!hxk_part_ok(&h,35,b.data(),b.size()));
        auto x=h; x.layout.win[3]++; reject(x);
        x=h; x.layout.grid[7][27][1]++; reject(x);
        x=h; x.flags|=64; reject(x);
        x=h; x.flags|=HXK_NT_STACK|HXK_NT; reject(x);
        // A legacy 2160p header does not pin output hashes. Its write hints
        // are still validated below by hxk_part_ok when part 34 is loaded.
        if(!(h.flags&HXK_NT_STACK) || h.oh==1440){
            x=h; x.flags^=HXK_NT_STACK; reject(x);
        }
        if(h.flags&HXK_NT_STACK){
            for(unsigned i=5;i<=34;i++) if(i!=6){
                x=h; x.part[i].hash^=1; reject(x);
            }
            x=h; x.flags^=HXK_FLAG_RO_WEIGHTS; reject(x);
        }
        x=h; x.magic[5]++; reject(x);
        x=h; x.n_stages--; reject(x);
        x=h; x.lw++; reject(x);
        if(h.oh==1440){
            x=h; x.lw=h.lh==720?1920:1280; x.lh=h.lh==720?1080:720;
            reject(x); // even with a recomputed header checksum
            // All validated output flavours, including RO, which leaves part 34 unchanged.
            const uint32_t pins[2][4]={{0x6b374172u,0xaf4051b6u,0xdd95a063u,0x38f07957u},
                                       {0x18dec413u,0x6181f157u,0x757164e6u,0x145b73aau}};
            for(unsigned flavour=0;flavour<4;++flavour) for(unsigned ro=0;ro<2;++ro){
                x=h;
                x.flags=HXK_MVLO|HXK_RG16F|(flavour&1)|((flavour&2)<<1)|(ro<<4);
                x.part[34].hash=pins[h.lh==1080][flavour];
                x.hash=hxk_hash(&x,offsetof(HxkHeader,hash));
                assert(hxk_header_ok(&x,x.bytes));
                x.part[34].hash=pins[h.lh==720][flavour]; reject(x);
                x.part[34].hash=pins[h.lh==1080][flavour^2]; reject(x);
                x.part[34].hash=pins[h.lh==1080][flavour^1]; reject(x);
            }
            for(unsigned i=0;i<2;i++){ x=h; x.part[i].hash^=1; reject(x); }
        }
        x=h; x.ow++; reject(x);
        x=h; x.hash++; assert(!hxk_header_ok(&x,x.bytes));
        assert(hxk_expo_bytes(&h)==HXK_EXPO_SMALL && h.layout.expo*4<=HXK_EXPO_SMALL);
        for(unsigned i=2;i<5;i++){ x=h; x.part[i].hash^=1; assert(hxk_expo_bytes(&x)==HXK_EXPO_FULL); }
        x=h; x.flags^=HXK_WAVE32; assert(hxk_expo_bytes(&x)==HXK_EXPO_FULL);
        for(unsigned i=0;i<35;i++){
            x=h; x.part[i].offset++; reject(x);
            x=h; x.part[i].size=0xfffffffc; reject(x);
            auto p=b.data()+h.part[i].offset;
            auto n=h.part[i].size;
            assert(hxk_part_ok(&h,i,p,n));
            assert(!hxk_part_ok(&h,i,p,n-1));
            p[n-1]^=1; assert(!hxk_part_ok(&h,i,p,n)); p[n-1]^=1;
            if(i==34){
                x=h; x.flags^=HXK_NT;
                assert(!hxk_part_ok(&x,i,p,n));
            }
            // The read-only flag and the shaders must agree, stage by stage.
            x=h; x.flags^=HXK_FLAG_RO_WEIGHTS;
            assert(bool(hxk_part_ok(&x,i,p,n))==!hxk_ro_part(i));
            if((h.flags&HXK_FLAG_RO_WEIGHTS) && hxk_ro_part(i)){
                // Drop NonWritable from the binding 14 variable (the 3rd decoration after its binding).
                for(size_t at=20,hit=0;at<n && !hit;){
                    uint32_t w[4]; memcpy(w,p+at,n-at<16?n-at:16);
                    if(w[0]==(4u<<16|71) && w[2]==33 && w[3]==14){
                        hit=at+32;
                        uint32_t ro[3]; memcpy(ro,p+hit,12);
                        assert(ro[0]==(3u<<16|71) && ro[1]==w[1] && ro[2]==24);
                        p[hit+8]=19; x=h; x.part[i].hash=hxk_hash(p,n);
                        assert(!hxk_part_ok(&x,i,p,n)); p[hit+8]=24;
                    }
                    at+=(w[0]>>16)*4;
                    assert(at<n || hit);
                }
                assert(hxk_part_ok(&h,i,p,n));
            }
            if(i>=2){
                p[0]^=1; x=h; x.part[i].hash=hxk_hash(p,n);
                assert(!hxk_part_ok(&x,i,p,n)); p[0]^=1;
            }
        }
    }
}
