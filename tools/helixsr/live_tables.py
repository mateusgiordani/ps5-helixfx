# SPDX-License-Identifier: GPL-3.0-only
"""Build the private Model E resource tables for the ViceFX F4 graphics worker."""
from pathlib import Path
from collections import defaultdict
import struct

root = Path(__file__).resolve().parents[2]
src = root/'native/m3b3/fsr4'
base = root/'artifacts/model-e-1440-mvlo'
staged = root/'artifacts/ps5-build/native/m3b3/fsr4'


def rows(d):
    return [(op,list(map(int,a))) for op,*a in map(str.split,(d/'frame.txt').read_text().splitlines())]


def constants(d):
    blob=(d/'frame.bin').read_bytes()
    out=[]
    for op,a in rows(d):
        if op in ('upload','patch') and a[0]==2:
            _,start,n,pos=a
            assert start==len(out)*524288
            out.append(blob[pos:pos+min(n,8192)].ljust(8192,b'\0'))
    assert len(out)==5
    return out


def generate():
    d=base/'compact'
    ops=rows(d)
    data=(d/'frame.bin').read_bytes()
    out=[]
    def table(typ,name,values):
        out.append('static const '+typ+' '+name+'[]={')
        for v in values:
            out.append('{'+','.join(str(i) for i in v)+'},')
        out.append('};')
    def array(name,b):
        assert len(b)%4==0
        out.append('alignas(16) static const uint32_t '+name+'[]={')
        for i in range(0,len(b),128):
            out.append(','.join(hex(x[0]) for x in struct.iter_unpack('<I',b[i:i+128]))+',')
        out.append('};')
    def select(tag):
        return [a for op,a in ops if op==tag]
    out.append("""
#define F4_WEIGHTS "HelixSR Model E MVLO"
#define F4_TEACHER "unavailable"
#define F4_TEACHER_NATIVE_N 0
#define F4_TEACHER_ULTRA_4U 0
#define F4_STU_NATIVE 0
#define F4_NW 1
#define F4_MAXK 20
#define F4_NVAR 1
static const f4_blob f4_w_tab[1]={};
static const f4_variant f4_var_tab[1]={{"HelixSR E","1080p to 1440p",0,2560,1440,1920,1080,126877696,20,{}}};
struct HxBuffer {unsigned id,size,usage; const uint32_t *data;};
struct HxImage {unsigned id,w,h,fmt;};
struct HxLayout {unsigned slot,type,count;};
struct HxPipe {const uint32_t *spv; unsigned words,first,count;};
struct HxDescriptor {unsigned slot,element,type,resource,offset; uint64_t bytes;};
struct HxDispatch {unsigned pipeline,x,y,z,first,count;};
struct HxPlan {unsigned start,count; const uint32_t *args; unsigned x,y,prevY,prevX,y2,x2,reset;};
""")
    mem={k:m for k,m,off in select('memory') if off==0}
    uploads={k:data[pos:pos+n] for k,off,n,pos in select('upload') if off==0}
    assert mem[1]==2 and not select('copy') and all(not a[-1] for a in select('fill'))
    buffers=[]
    for k,n,u in select('buffer'):
        if k==1:continue
        b=uploads.get(mem[k])
        name='nullptr'
        if b is not None:
            assert len(b)==n
            name='hx_weights_'+str(k)
            array(name,b)
        buffers.append((k,n,u,name))
    table('HxBuffer','hx_buffers',buffers)
    images={k:(w,h,83 if fmt==76 else fmt) for k,w,h,fmt,*_ in select('image')}
    table('HxImage','hx_images',[(k,*v) for k,v in images.items()])
    ext={a[1]:512+[2,1,0,3][a[0]] for a in select('external')}
    views={k:ext.get(im,im) for k,im,fmt in select('view')}
    for k,im,fmt in select('view'):
        assert im in ext or images[im][2]==(83 if fmt==76 else fmt)
    shaders={}
    for k,n,pos in select('shader'):
        name='hx_shader_'+str(k)
        shaders[k]=(name,n//4)
        assert data[pos:pos+4]==bytes.fromhex('03022307')
        array(name,data[pos:pos+n])
    pl=dict(select('pl'))
    samplers={a[0]:a[1] for a in select('sampler')}
    layouts=defaultdict(list)
    for k,*a in select('layout'):layouts[k].append(a)
    pipes=[]; pids={}; ls=[]
    for k,l,sh,wave in select('pipe'):
        assert wave==64
        layout=layouts[pl[l]]
        pids[k]=(len(pipes),layout)
        pipes.append((*shaders[sh],len(ls),len(layout)))
        ls.extend(a[:3] for a in layout)
    assert len(pipes)==20
    table('HxLayout','hx_layouts',ls)
    table('HxPipe','hx_pipes',pipes)
    bindings=defaultdict(list)
    ds=[]; calls=[]; starts=[0]
    for op,a in ops:
        if op=='next':
            starts.append(len(calls))
            if len(starts)==4:break
        if op in ('img','buf'):bindings[a[0]].append(a[1:])
        if op!='dispatch':continue
        pipe,key,x,y,z=a
        ix,layout=pids[pipe]
        first=len(ds)
        for slot,typ,count,samp in layout:
            if samp:ds.append((slot,0,0,samplers[samp],0,0))
        for slot,elem,typ,res,*tail in bindings[key]:
            if typ in (2,3):
                ds.append((slot,elem,typ,views[res],0,0))
            else:
                off,size=tail
                if res==1:
                    off-=(len(starts)-1)*524288
                    assert 0<=off and off+size<=8192
                ds.append((slot,elem,typ,res,off,str(size)+'ull'))
        assert len(ds)-first==sum(a[2] for a in layout)
        calls.append((ix,x,y,z,first,len(ds)-first))
    assert starts==[0,24,42,65]
    table('HxDescriptor','hx_descriptors_table',ds)
    table('HxDispatch','hx_dispatches',calls)
    original=constants(d)
    ja,jb,reset,gap=[constants(base/n) for n in ('jitter-a','jitter-b','reset','gap')]
    plans=[]
    for f in range(3):
        name='hx_template_'+str(f)
        array(name,original[f])
        changes=lambda a,b:[i for i in range(0,8192,4) if a[i:i+4]!=b[i:i+4]]
        jit=changes(original[f],ja[f])
        assert len(jit)==(4 if not f else 6)
        xy=[*jit[:2],*(jit[2:4] if f else [0,0]),*jit[-2:]]
        for probe,jx,jy in [(ja,.25,-.375),(jb,-.125,.3125)]:
            assert all(struct.unpack_from('<f',probe[f],i)[0]==val for i,val in zip(xy,[jx,jy,jy,jx,jy,jx]) if i)
        flags=changes(original[f],reset[f])
        assert len(flags)==int(f!=0)
        if flags:assert struct.unpack_from('<I',reset[f],flags[0])[0]==1
        plans.append((starts[f],starts[f+1]-starts[f],name,*xy,flags[0] if flags else 0))
    table('HxPlan','hx_plans',plans)
    (staged/'fsr4_f4_data.h').write_text('\n'.join(out)+'\n',encoding='ascii')
    print('F4 live tables:',len(calls),'dispatch templates,',len(pipes),'pipelines')


if __name__=='__main__':
    generate()

