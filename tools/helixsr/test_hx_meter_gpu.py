"""Desktop-only exercise of both SPIR-V files embedded by build_meter.sh."""
from pathlib import Path
import struct
import sys
from hx_meter import decode

root=Path(__file__).resolve().parents[2]/'artifacts'
sys.path[:0]=[str(root/'ps5ctl/taa-gpu-lib'),str(root/'klog/libs')]
import wgpu
import numpy as np
folder=root/(sys.argv[1] if len(sys.argv)>1 else 'hx-meter')
adapter=wgpu.gpu.request_adapter_sync(power_preference='high-performance')
print(adapter.info['device'],adapter.info['backend_type'])
d=adapter.request_device_sync(required_features=['texture-adapter-specific-format-features'])
q=d.queue
B,U=wgpu.BufferUsage,wgpu.TextureUsage
trace=d.create_buffer(size=98304,usage=B.STORAGE|B.COPY_SRC|B.COPY_DST)
control=d.create_buffer(size=32,usage=B.UNIFORM|B.COPY_DST)
def image(w,h,usage,value):
    tex=d.create_texture(size=(w,h,1),format='rgba16float',usage=usage|U.COPY_DST)
    q.write_texture(dict(texture=tex),np.full((h,w,4),value,'e'),dict(bytes_per_row=w*8),(w,h,1))
    return tex.create_view()
src=[image(1280,720,U.TEXTURE_BINDING,v) for v in (.03125,.0625)]
taa=image(3840,2160,U.STORAGE_BINDING,.015625)
hx=image(3840,2160,U.STORAGE_BINDING,.046875)
def pipeline(name):
    spv=(folder/f'meter_{name}.spv').read_bytes()
    elf=folder/'vicefx-meter.elf'
    assert spv in elf.read_bytes()
    mod=d.create_shader_module(code=spv)
    return d.create_compute_pipeline(layout='auto',compute={'module':mod,'entry_point':'main'})
def bind(pipe,source,dest):
    entries=[dict(binding=1,resource=dest),dict(binding=2,resource={'buffer':trace}),dict(binding=3,resource={'buffer':control})]
    if source is not None:entries.append(dict(binding=0,resource=source))
    return d.create_bind_group(layout=pipe.get_bind_group_layout(0),entries=entries)
pre,post=pipeline('in'),pipeline('out')
ins=[bind(pre,i,taa) for i in src]
out=bind(post,None,hx)
def run(i,reset=0,override=None):
    q.write_buffer(control,0,struct.pack('<8I',i,i+80,i+130,reset,3,0,0,0))
    e=d.create_command_encoder()
    for pipe,group in [(pre,override if override is not None else ins[(i//16)%2]),(post,out)]:
        p=e.begin_compute_pass()
        p.set_pipeline(pipe);p.set_bind_group(0,group);p.dispatch_workgroups(1);p.end()
    q.submit([e.finish()])
for i in range(512):run(i)
data=bytes(q.read_buffer(trace,0,32768))
rows=decode(data)
for i,r in enumerate(rows):
    assert r[7:10]==((0,0,32) if i==0 else (16384,16384,32 if i%16 else (48 if i%32 else 16))), (i,r)
    np.testing.assert_allclose([r[4],r[5],r[12]],[.03125*(1+(i//16)%2),.015625,.046875],rtol=.0001)
run(512)
assert bytes(q.read_buffer(trace,0,32768))==data
run(16,1)
try:decode(bytes(q.read_buffer(trace,0,32768)))
except ValueError as ex:assert 'gap' in str(ex)
else:raise AssertionError('accepted reset')
print('512 frames, alternating stops, frozen output, reset veto OK')

q.write_buffer(trace,0,data)
for value in (0.,.5):
    control_src=image(1280,720,U.TEXTURE_BINDING,value)
    run(0)
    run(1,override=bind(pre,control_src,taa))
    control_rows=decode(bytes(q.read_buffer(trace,0,32768)))
    assert control_rows[1][7:10]==(0,0,32)
run(1,override=bind(pre,image(1280,720,U.TEXTURE_BINDING,float('nan')),taa))
try:decode(bytes(q.read_buffer(trace,0,32768)))
except ValueError as ex:assert 'invalid luminance' in str(ex)
else:raise AssertionError('accepted NaN')
print('black, highlight and invalid input controls OK')
