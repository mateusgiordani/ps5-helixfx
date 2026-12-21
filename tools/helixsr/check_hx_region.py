"""Check the mapped PS5 module, including zero-fill, before promoting a build."""
from pathlib import Path
from struct import unpack_from
import sys
PAGE = 16384
LIMIT = 32 << 20
MAGIC = b'\x7fELF\x02\x01'

def region(blob):
    spans = []
    off = blob.find(MAGIC)
    while off >= 0:
        if off+64 <= len(blob) and unpack_from('<H',blob,off+16)[0] == 0xfe18:
            table = off+unpack_from('<Q',blob,off+32)[0]
            stride, count = unpack_from('<HH',blob,off+54)
            if stride != 56 or not 0<count<64 or table+count*stride>len(blob):
                raise ValueError('invalid program headers')
            ranges = []
            for i in range(count):
                kind,_,pos,va,_,size,mem,_ = unpack_from('<II6Q',blob,table+i*stride)
                if kind != 1:
                    continue
                if size > mem or off+pos+size>len(blob) or va+mem >= 1<<64:
                    raise ValueError('invalid PT_LOAD')
                if mem:
                    ranges.append((va//PAGE, (va+mem+PAGE-1)//PAGE))
            if not ranges:
                raise ValueError('missing segments')
            spans.append((max(b for _,b in ranges)-min(a for a,_ in ranges))*PAGE)
        off = blob.find(MAGIC, off+1)
    if not spans:
        raise ValueError('missing SCE module')
    return max(spans)

def check(data):
    used=region(data)
    if used>LIMIT:
        raise ValueError(f'mapped module {used} exceeds {LIMIT} bytes')
    return used

if __name__=='__main__':
    if len(sys.argv)<2:
        sys.exit('provide ELF path')
    for path in sys.argv[1:]:
        used=check(Path(path).read_bytes())
        print(f'{path}: {used//1024} KiB mapped, {(LIMIT-used)//1024} KiB free in early region')
