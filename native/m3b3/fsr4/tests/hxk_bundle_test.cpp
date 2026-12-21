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
    assert(argc>1);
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
        x=h; x.flags|=16; reject(x);
        x=h; x.magic[5]++; reject(x);
        x=h; x.n_stages--; reject(x);
        x=h; x.lw++; reject(x);
        x=h; x.ow++; reject(x);
        x=h; x.hash++; assert(!hxk_header_ok(&x,x.bytes));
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
            if(i>=2){
                p[0]^=1; x=h; x.part[i].hash=hxk_hash(p,n);
                assert(!hxk_part_ok(&x,i,p,n)); p[0]^=1;
            }
        }
    }
}
