"""Run from repository root after test_guide.py. Requires private motion harness and RUN crops."""
import sys
from pathlib import Path
base=Path(__file__).resolve().parents[2]/'artifacts/ps5ctl/link-live01'
sys.path.insert(0,str(base))
from phase_overlap import np, rc
mode=sys.argv[1]
assert mode in ('full','selective','guarded')
import os,subprocess,shutil,tempfile
os.environ['PATH']=r'C:\msys64\ucrt64\bin;'+os.environ['PATH']
src=base.parent/'live-135680-v1/motion-test/hx'
work=Path(tempfile.mkdtemp(dir=base,prefix='guide-'))
dest=work/'hx';dest.mkdir()
print(work,flush=True)
for file in ['patch.exe','plans','blob','motion.exe']:shutil.copyfile(src/file,dest/file)
for name in ['pan02','night2','pan03']:
 p,=(base/name/'run').glob('*.hxb')
 s=rc.sample(np.fromfile(p,'<u4').reshape(16,-1),p.name,(p.parent/'result.log').read_text(),1596300147,0)
 rgb=s[1][2].copy()
 mv=s[1][3].astype('e')
 depth=s[2].view('f').reshape(16,2,40,64)
 color=np.load(Path.cwd()/'artifacts'/('guide-'+mode)/(name+'.npy'))
 for file,img in [('scene',rgb),('motion',mv),('depth',depth)]:
  with open(work/(file+'.bin'),'wb') as stream:
   for t in range(32):
    a=np.tile(img[t%16,0],(18,20)+(1,)*(img.ndim-4))
    a[:,640:]=np.tile(img[t%16,1],(18,10)+(1,)*(img.ndim-4))
    if file=='scene':
     for i in range(2):a[360:,640*i:640*(i+1)]=np.tile(color[t%16,i],(9,10,1))
    a.tofile(stream)
 for scale in (int(mode!="full"),):
  j=np.zeros((32,3),'f');j[:,:2]=-scale*np.tile(s[1][4],(2,1));j[0,2]=1
  j.tofile(dest/'jit.bin')
  tag=name+str(scale)
  with open(work/(tag+'.log'),'w') as log:
   for exe in ['patch.exe','motion.exe']:subprocess.run([str(dest/exe)],cwd=dest,stdout=log,stderr=log,check=True)
  a=np.memmap(dest/'replay.rgba16',mode='r',dtype='e',shape=(32,2160,3840,4))
  z=np.array([[a[:16,y:y+120,x:x+192,:3] for x in (768,2688)] for y in (480,1560)])
  assert np.isfinite(z).all()
  np.save(work/(tag+'.npy'),z)
  del a
  print(tag,'done',flush=True)

