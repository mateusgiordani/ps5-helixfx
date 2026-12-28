"""Read HX exposure diagnostics. One immutable 512-record batch per load."""
import math
from pathlib import Path
import struct
import sys

FRAME=struct.Struct('<4I2f4I3f3I')

def decode(blob):
    if len(blob)!=512*FRAME.size:
        raise ValueError('expected 512 records')
    prev = None
    records=[]
    for i,r in enumerate(FRAME.iter_unpack(blob)):
        seq,call,reset,build,src,taa,bad,n,q,mid,jx,jy,hx,bad2,end,tag=r
        if tag!=0x31455848 or end!=seq or not build:
            raise ValueError(f'incomplete frame {i}')
        if bad or bad2 or not all(math.isfinite(x) and x>=0 for x in (src,taa,hx)):
            raise ValueError(f'invalid luminance {i}')
        if not(abs(jx)<1 and abs(jy)<1 and q<=n<=16384 and mid<64):
            raise ValueError(f'invalid metadata {i}')
        if reset not in (0,1) or ((not i or reset) and (n or q or mid!=32)):
            raise ValueError(f'invalid initial history {i}')
        if i and (reset or build!=prev[3] or (seq-prev[0])%2**32!=1 or (call-prev[1])%2**32!=1):
            raise ValueError(f'gap, reset or model change {i}')
        records.append(r)
        prev=r
    return records

def gains(records):
    # Quantized median in stops. Reject edge bins rather than integrating clipped motion.
    state=0.
    for r in records:
        n,q,mid=r[7:10]
        use=n>=4096 and 2*q>=n and 0<mid<63 and not r[2]
        step=(mid-32)/16 if use else 0.
        state=0 if r[2] else state*31/32 + step
        yield use, step, state

def report(records):
    import statistics
    est=list(gains(records))
    print('frames',len(records),'build',records[0][3],'qualified',sum(t[0] for t in est))
    for name,index in [('input',4),('TAA',5),('HX',12)]:
        y=[r[index] for r in records]
        if min(y)<=0:
            print(name,'contains black frames, log ratio unavailable')
            continue
        for mode in ('raw','normalized'):
            z=[math.log2(a)-(t[2] if mode=='normalized' else 0) for a,t in zip(y,est)]
            delta=[b-a for a,b in zip(z,z[1:])]
            print(name,mode,'absolute step p95 (stops)',round(sorted(map(abs,delta))[485],5),
                  'lag32',round(statistics.correlation(delta[:-32],delta[32:]),4)
                  if min(map(statistics.pstdev,(delta[:-32],delta[32:])))>0 else 'constant')
if __name__=='__main__':
    report(decode(Path(sys.argv[1]).read_bytes()))
