"""Paths, format checks and evidence writers shared by the private experiments."""
from pathlib import Path
import hashlib,json,shutil,struct,time,sys,os
import numpy as np
D=Path(__file__).resolve().parent
root=D.parents[2]
L=root/'logs/pre_editor/static-lighting-visibility'
F=L.parent/'light-delivery'
R=L.parent/'lighting-transport'
U=Path('C:/dev/GEngine-LocalProjects/SunTempleDelivery')
A=root/'runtime/tmp/asset-pipeline/GEngine Showcase'
B=Path('C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64')
O=F/'observe4/Release'
Y=np.array([.2126,.7152,.0722])
projects={'Temple':(U/'Baked.geproject',U/'Assets/Scenes/Baked.gescene'),
          'Sponza':(A/'GEngine Showcase.geproject',A/'Assets/Scenes/Sponza/Atrium - Native Reference.gescene'),
          'Bistro':(A/'GEngine Showcase.geproject',A/'Assets/Scenes/Bistro/Integrated Appearance.gescene')}
assert root==Path('C:/dev/GEngine-pre-editor') and __debug__ and L.resolve()==L
def read(p):return json.loads(Path(p).read_bytes())
def sha(p):
    h=hashlib.sha256()
    with Path(p).open('rb') as f:
        for data in iter(lambda:f.read(2**20),b''):h.update(data)
    return h.hexdigest()
def write(p,obj):
    def fix(x):
        if isinstance(x,np.ndarray):return x.tolist()
        if isinstance(x,np.generic):return x.item()
        if isinstance(x,Path):return x.as_posix()
        raise TypeError(type(x))
    with Path(p).open('x') as f:json.dump(obj,f,indent=1,default=fix,allow_nan=False)
def room(reserve=0):
    space=shutil.disk_usage(L).free
    if space<=(20<<30)+reserve or (L/'halt').exists():raise RuntimeError(('disk',space,reserve))
    return space
def output(label,amount=0):
    p=L/label
    assert p.resolve()==p and p.parent==L and not p.exists()
    room(amount)
    p.mkdir()
    return p
def unit(v):return v/np.maximum(1.e-14,np.linalg.norm(v,axis=-1,keepdims=True))
def gelm(key,include=False):
    project,scene=projects[key]
    ref=read(scene)['view']['directionalLightmap']
    path=project.parent/ref['uri'][10:]
    assert sha(path)==ref['sha256']
    with path.open('rb') as f:
        magic,w,h,lv,n,nt,nc,nb,nf=struct.unpack('<8s8I',f.read(40))
        assert magic in [b'GELM0003',b'GELM0005']
        f.seek(nb,1)
        for _ in range(nf): f.seek(struct.unpack('<I',f.read(4))[0]+32,1)
        draws=list(struct.iter_unpack('<Q5I32s',f.read(n*60)))
        if not include:return path,draws
        count=3 if magic==b'GELM0005' else 7
        nx=w*h*(21 if lv==3 else 16)//16
        words=np.frombuffer(f.read(path.stat().st_size-f.tell()-nx*count*8),'<u4')
        atlas=np.frombuffer(f.read(),'<f2').reshape(count,nx,4)
    return draws,words,atlas,(w,h,lv,nt,nc,count)
def env(tmp):
    e={k:v for k,v in os.environ.items() if not k.upper().startswith(('GENGINE','GE43_','JPH_','PYTHONPATH'))}
    e.update(TEMP=str(tmp),TMP=str(tmp),PYTHONDONTWRITEBYTECODE='1',OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    return e
def hdr(path):
    a=np.fromfile(path,dtype='<f2').reshape(1080,1920,4)[::-1,:,:3].astype('f')
    assert np.isfinite(a).all()
    return a
