# SPDX-License-Identifier: GPL-3.0-only
"""Private 720->1440 Model E split. Both networks run full frame."""
from pathlib import Path
import sys,struct as st,hashlib
from stage_wave32 import stage,edit
here=Path(__file__).resolve().parent
art=here.parents[1]/'artifacts'
out=art/'wavesplit-ps5'
sys.path.insert(0,str(art/'wave32-ps5/packer'))
from pack_hxbin import fnv64

def split(spv,right):
    # Predicate only the external color stores, leaving all recurrent writes intact.
    w=list(st.unpack('<%dI'%(len(spv)//4),spv))
    words=w[:5]
    def alloc():
        words[3]+=1
        return words[3]-1
    def op(code,*args):
        words.extend([((len(args)+1)<<16)|code,*args])
    cut=alloc()
    i=5
    count=0
    loads=set()
    vectors={}
    signed={}
    types={}
    target=boolean=None
    inserted=False
    while i<len(w):
        code=w[i]&65535
        n=w[i]>>16
        assert n and i+n<=len(w)
        q=w[i+1:i+n]
        if code==71 and q[1:]==[33,65]: target=q[0]
        if code==20:boolean=q[0]
        if code==21 and q[1]==32:signed[q[2]]=q[0]
        if code==23:vectors[q[0]]=q[1:]
        if code==124:types[q[1]]=q[0]
        if code==61 and q[2]==target:loads.add(q[1])
        if code==54 and not inserted:
            op(43,signed[0],cut,1280)
            inserted=True
        if code==99 and q[0] in loads:
            assert vectors[types[q[1]]]==[signed[0],2]
            x,cond,label,end=[alloc() for _ in range(4)]
            op(81,signed[0],x,q[1],0)
            op(174 if right else 176,boolean,cond,x,cut)
            op(247,end,0)
            op(250,cond,label,end)
            op(248,label)
            op(code,*q)
            op(249,end)
            op(248,end)
            count+=1
        else:op(code,*q)
        i+=n
    assert count==8,count
    return st.pack('<%dI'%len(words),*words)

def build():
    out.mkdir(exist_ok=True)
    tables=[[] for _ in range(7)]
    B,I,L,P,D,J,F=tables
    blob=bytearray()
    def add(data):
        blob.extend(bytes(-len(blob)%16))
        pos=len(blob)
        blob.extend(data)
        return pos
    sizes=[4,4,3,4,8,6,10]
    phases=[[],[],[]]
    for side,width in enumerate((32,64)):
        raw=(art/f'wave{width}-ps5/model-e-w{width}-1280x720-2560x1440.hxbin').read_bytes()
        assert hashlib.sha256(raw).hexdigest()==['8ced76018bd334aa8d6d24debf4630d7227ecbe45c1d61fe9554711a711f1469','e95d924c20be8eeec40d52ef61b07e9e4d718047c93d33f0319895e832e732c0'][side]
        counts=st.unpack_from('<8I',raw,40)
        r=[]
        off=88
        for size,num in zip(sizes,counts):
            end=off+size*num*4
            r.append(list(st.iter_unpack('<%dI'%size,raw[off:end])))
            off=end
        src=raw[off:]
        b,im,l,p,d,j,f=r
        assert len(src)==counts[-1] and len(p)==16
        delta=side*200
        for idx,size,usage,pos in b:
            B.append((idx+delta,size,usage,add(src[pos:pos+size]) if pos!=0xffffffff else pos))
        I.extend((idx+delta,*rest) for idx,*rest in im)
        for k,(pos,n,layout,num) in enumerate(p):
            code=src[pos:pos+n*4]
            if k==14:code=split(code,side)
            (out/f'pipe{len(P):02}.spv').write_bytes(code)
            P.append((add(code),len(code)//4,len(L)+layout,num))
        L.extend(l)
        for phase,(start,num,pos,*params) in enumerate(f):
            args=src[pos:pos+8192]
            if not side:F.append([0,0,add(args),*params])
            else:
                at=F[phase][2]
                assert args==blob[at:at+8192] and params==F[phase][3:]
            for pipe,x,y,z,first,numdesc in j[start:start+num]:
                phases[phase].append((pipe+side*16,x,y,z,len(D),numdesc))
                for slot,elem,kind,idx,*rest in d[first:first+numdesc]:
                    if idx==515:assert pipe==14 and slot==65 and kind==3
                    if kind and 1<idx<512:idx+=delta
                    D.append((slot,elem,kind,idx,*rest))
    for plan,jobs in zip(F,phases):
        plan[:2]=[len(J),len(jobs)]
        J.extend(jobs)
    assert [x[1] for x in F]==[40,28,38]
    mem=sum(b[1] for b in B)+sum(x*y*(8 if fmt==97 else 4) for _,x,y,fmt in I)+8*8192+(16<<20)
    data=b''.join(st.pack('<%dI'%size,*row) for size,t in zip(sizes,tables) for row in t)+blob
    hdr=st.pack('<8s16IQQ',b'HXPS5B01',1,10,1280,720,2560,1440,mem,8192,*map(len,tables),len(blob),fnv64(data),0)
    dest=out/'model-e-wsplit-1280x720-2560x1440.hxbin'
    dest.write_bytes(hdr+data)
    print(mem/2**20,hashlib.sha256(hdr+data).hexdigest(),flush=True)
if __name__=='__main__' and len(sys.argv)==1:build()


def prepare(tree,src,driver):
    stage(tree,src,driver)
    m=tree/'native/m3b3/fsr4'
    edit(m/'hx_bundle.h',('HX_MAX_PIPES = 24u','HX_MAX_PIPES = 32u'),
         ('HX_MAX_PASSES_PER_FRAME = 32u','HX_MAX_PASSES_PER_FRAME = 40u'),
         ('h.n_pipes!=16','h.n_pipes!=32'),('model-e-w32-','model-e-wsplit-'),
         ('WAVE32 = 1u << 2','WAVE32 = 1u << 3'),('expected wave32','expected split'))
    edit(m/'helixsr_byof.inc',('w[2] == 0x4832u','w[2] == (k < 16 ? 0x4832u : 0x4864u)'),
         ('model-e-w32-','model-e-wsplit-'),('HX W32 test','HX SPLIT left32 right64 test'))
    edit(m/'fsr4_f4.inc',('#define F4_KMAX 24','#define F4_KMAX 32'),
         ('dci.maxSets = 256','dci.maxSets = 512'),
         ('STORAGE_BUFFER, 1024','STORAGE_BUFFER, 4096'),
         ('SAMPLED_IMAGE, 512','SAMPLED_IMAGE, 1024'),
         ('STORAGE_IMAGE, 256','STORAGE_IMAGE, 512'),
         ('!(body[i+4] & 0x8000u)','!!(body[i+4] & 0x8000u) != (count < expected/2)'),
         ('HX W32 verified','HX SPLIT verified'),('HX W32 refused','HX SPLIT refused'),
         ('%d wave32 dispatches','%d mixed dispatches'),('%d direct wave32','%d mixed'),
         ('ndisp <= 0 || !hx_w32_guard','ndisp != (s.hx_phase==0 ? 40 : s.hx_phase==1 ? 28 : 38) || !hx_w32_guard'))
    edit(driver,('nir->info.max_subgroup_size = 32;\n      }\n      radv_shader_choose','''nir->info.max_subgroup_size = 32;
      } else if (nir->info.stage == MESA_SHADER_COMPUTE && stage->spirv.size >= 20 &&
                 ((const uint32_t *)spirv)[2] == 0x4864u) {
         nir->info.api_subgroup_size = 64;
         nir->info.min_subgroup_size = 64;
         nir->info.max_subgroup_size = 64;
      }
      radv_shader_choose'''))
    guard=(m/'fsr4_f4.inc').read_text().split('static inline bool hx_w32_guard',1)[1].split('\n}',1)[0]
    Path('/tmp/wave_guard.h').write_text('static inline bool hx_w32_guard'+guard+'\n}\n')
    t=(here/'wave_guard_test.cpp').read_text().replace('==16','==32').replace('j<16','j<32').replace('word==0x4832','word==(j<16?0x4832:0x4864)').replace('20,14,19','40,28,38').replace('0x8041u','k<plan.count/2?0x8041u:0x41u').replace('Wave32','Split')
    Path('/tmp/wave_guard_test.cpp').write_text(t)
if __name__=='__main__' and len(sys.argv)>1:prepare(*map(Path,sys.argv[1:]))
