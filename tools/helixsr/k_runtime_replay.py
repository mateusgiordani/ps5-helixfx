# SPDX-License-Identifier: GPL-3.0-only
"""Build a private K runtime replay TU reusing the reference Vulkan fixtures.

Usage: python3 k_runtime_replay.py k_frame.cpp > runtime.cpp (in a NEW directory).
No source shaders, frames.bin, arena.bin or ktable.h needed for this replay.
"""
from pathlib import Path
import sys

src = Path(sys.argv[1]).read_text()


def splice(start, stop, value):
    global src
    a = src.index(start)
    b = src.index(stop, a)
    src = src[:a] + value + '\n' + src[b:]


splice('#include "k_plan.h"', '#define REQUIRE', '''#define HXK_HOST_TEST
#include "helixsr_k_byof.inc"
#include "hxk_resources.h"
#include "hxk_record.h"''')
splice('#pragma pack(push', 'static VkPhysicalDevice ph', '')
splice('static std::vector<char> load', 'static VkDeviceMemory grab', '')
splice('static Pipe pipe(', '    std::map<unsigned, unsigned> bind', '''
static Pipe pipe(const std::string& file, const std::map<unsigned, std::vector<VkSampler>>& samplers,
                 const uint8_t* data, size_t bytes) {
    std::vector<unsigned> w(bytes / 4);
    memcpy(w.data(),data,bytes);
''')
src = src.replace('mi.codeSize = raw.size()', 'mi.codeSize = bytes')
splice('static void run(', 'int main(', '')
splice('    const bool swap', '    VkApplicationInfo', '''
    REQUIRE(argc==4 && limit && limit<=480);
    const bool swap=false, narrow=getenv("K_NARROW")!=nullptr;
''')
splice('    // K_DUMPED:', '    const unsigned host', '''
    struct Backend {
        Pipe pipelines[33];
        std::vector<char> uploadData;
        const std::map<unsigned, std::vector<VkSampler>> &input,&out,&keep;
        bool allocate(const HxkHeader&) { uploadData.resize(4); return true; }
        bool upload(uint64_t off,const uint8_t* p,uint32_t n) {
            uint32_t count; memcpy(&count,uploadData.data(),4); ++count;
            memcpy(uploadData.data(),&count,4);
            auto sz=uploadData.size();
            uploadData.resize(sz+12+n);
            memcpy(uploadData.data()+sz,&off,8); memcpy(uploadData.data()+sz+8,&n,4);
            memcpy(uploadData.data()+sz+12,p,n); return true;
        }
        bool compile(unsigned i,const uint8_t* p,size_t n) {
            std::map<unsigned,std::vector<VkSampler>> none;
            pipelines[i]=pipe(std::to_string(i),i==3?input:i==4?keep:i==32?out:none,p,n);
            return true;
        }
    } b{{},{},inS,outS,copyS};
    hxk::Model model{};
    REQUIRE(hxk::load(model,argv[3],b,320ull<<20,props.limits.maxImageDimension2D));
    const auto& lay=model.h.layout;
    const auto& roles=lay.role;
    const unsigned ow=lay.ow,oh=lay.oh,total=limit;
    fprintf(stderr,"Minimum %llu peak stream part %zu narrow %d\\n",
            (U)hxk::minimum(model.h),f4_stream_peak,int(narrow));
    struct Span { uint64_t off; uint32_t n; };
''')
src = src.replace('windows[1].end','lay.win[3]').replace('auto ar = load("arena.bin")','auto& ar = b.uploadData')
splice('    Buf arena = buffer(', '    Buf ubo = buffer(', '''
    hxk::Resources resources;
    REQUIRE(resources.allocate(ph,dev,model.h,320ull<<20,getenv("K_COLOR_ATTACHMENT")!=nullptr));
    fprintf(stderr,"Internal allocation %llu bytes\\n",(U)resources.charged);
    Buf arena{resources.buffers[0],nullptr,lay.win[3]}, sums{resources.buffers[1],nullptr,resources.expo},
        reduced{resources.buffers[2],nullptr,resources.expo};
''')
splice('    im[80] = image(', '    auto get =', '''
    for(unsigned i=0;i<7;i++) {
        unsigned w=i<2?1:i<4?ow:i<6?lay.w84:lay.w86;
        unsigned h=i<2?1:i<4?oh:i<6?lay.h84:lay.h86;
        im[80+i]=Img{resources.images[i],resources.views[i],w,h};
    }
''')
splice('Frame F = frames[f]', '        auto crc', '''
        const unsigned j=f%240;
        if(VaryReset(f/240,j)) last=f;
        since=f-last;
        hxk::Frame F{};
        REQUIRE(hxk::frame(model,F,f,since,Halton(j%72+1,2)-0.5f,Halton(j%72+1,3)-0.5f));
        const unsigned scene=f/240;
''')
splice('        stamp();', '        VkBufferImageCopy r{};', '''
        hxk::Slots slots{};
        slots.arena=arena.b; slots.sums=sums.b; slots.reduced=reduced.b;
        slots.currentExposure=im[80].i;
        auto bind=[&](unsigned ix,const std::map<unsigned,Arg>& args) {
            auto& p=b.pipelines[ix];
            slots.stage[ix]={p.p,p.l,descriptors(p,args)};
        };
        if(F.expose) {
            bind(0,{{0,A(0)},{32,I(1)},{64,S(sums)}});
            bind(1,{{0,A(1)},{32,S(sums)},{64,S(reduced)}});
            bind(2,{{0,A(2)},{32,S(reduced)},{64,I(80)}});
        }
        std::map<unsigned,Arg> in{{0,A(3)},{64,{arena.b,roles[5].offset,roles[5].size,nullptr}}};
        for(unsigned i=0;i<8;i++) in[32+i]=I(F.input[i]);
        bind(3,in);
        bind(4,{{32,I(80)},{64,I(81)}});
        for(unsigned i=0;i<28;i++) {
            unsigned win=(i>=11 && i<24)?2:0;
            Arg a{arena.b,lay.win[win],lay.win[win+1]-lay.win[win],nullptr};
            std::map<unsigned,Arg> resources{{12,a},{13,a},{14,a}};
            if(i==27) for(unsigned k=0;k<11;k++) resources[k+1]=I(F.output[k]);
            bind(5+i,resources);
        }
        stamp();
        hxk::record(model,F,slots,cb,narrow);
        barrier();
        stamp();
''')
splice('    const char* names[]', '    _Exit(0);', '    resources.release();')
print(src)

