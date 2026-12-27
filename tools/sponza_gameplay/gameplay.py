"""G1 read-only source inventory and write-once evidence helpers."""
import hashlib, json, os, shutil, sys, time, struct
from pathlib import Path
from collections import Counter
import numpy as np
import psutil

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LOG = ROOT/'logs/pre_editor'
WORK = LOG/'gameplay-g1'
SHOW = Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
RELEASE = ROOT/'bin/Development/Release'
EDITOR = RELEASE/'GEngineEditor/GEngineEditor.exe'
SOURCE = LOG/'cinematic-2a/jobs/source02'
CINE = LOG/'sponza-cinematic/jobs'
BISTRO = LOG/'bistro-night/rigged'
BLENDER = Path('C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64')
EMBREE = BLENDER/'blender.shared/embree4.dll'
NAME = 'Sponza Night Gameplay'
SCENE = Path('Assets/Scenes/Showcase')/(NAME+'.gescene')
DAY = SHOW/SCENE.with_name('Sponza Day Cinematic.gescene')
GiB = 1 << 30

def check(test, reason):
    if not test: raise RuntimeError(str(reason))

def room(host=1.5):
    free = shutil.disk_usage(ROOT).free
    check(ROOT.drive=='C:' and WORK.resolve()==WORK and free>40*GiB and
          psutil.virtual_memory().available>host*GiB, ('Headroom',free,psutil.virtual_memory().available))
    return free

def read(p):
    return json.loads(p.read_bytes())

def sha(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        for block in iter(lambda:f.read(1<<20),b''): h.update(block)
    return h.hexdigest()

def digest(b):
    return hashlib.sha256(b).hexdigest()

def pin(p, expected):
    check(sha(p)==expected,('Input drift',p))

def put(p, value):
    check(p.resolve()==p and p.is_relative_to(WORK),'Private output only')
    p.parent.mkdir(exist_ok=True,parents=True)
    with p.open('xb') as f:
        if isinstance(value,(bytes,bytearray)): f.write(value)
        else: f.write((json.dumps(value,indent=2,allow_nan=False,default=lambda x:
             x.as_posix() if isinstance(x,Path) else x.tolist())+'\n').encode())

def fresh(name):
    room()
    check(name.replace('-','').isalnum() and name.isascii(),'Job label')
    out=WORK/name
    out.mkdir(parents=True)
    return out

def unit(a):
    return a/np.maximum(np.linalg.norm(a,axis=-1,keepdims=True),1.e-24)

def sphere(n):
    y=1-2*(np.arange(n)+.5)/n
    xz=np.sqrt(1-y*y)
    a=np.arange(n)*2.399963229728653
    return np.stack((np.sin(a)*xz,y,np.cos(a)*xz),axis=-1)

def bindings():
    return read(LOG/'cinematic-2a/sites01/bindings.json')['night']

def setup():
    return read(CINE/'scene-night-final/recipe.json')

def owners():
    return read(LOG/'cinematic-2a/domain01/owners.json')['owners']

def inputs():
    scene=read(SOURCE/'night.json')
    table=read(LOG/'cinematic-2a/domain01/owners.json')
    for name in ['vertices.bin','indices.bin','bitangents.bin','night.json']:
        pin(SOURCE/name,table['sourceHashes'][name])
    pin(DAY,'700c79b25df0ff61518094c3cbb41103ca3e1576a01f662a94a431b92e7292b8')
    pin(CINE/'scene-night-final/Sponza Night Cinematic.blend',scene['input'])
    pin(EMBREE,read(LOG/'cinematic-day/native01/native.json')['embree'])
    check(len(table['owners'])==29 and scene['faces']==5374372,'Cinematic source closure')

def baseline():
    room()
    inputs()
    check(not (SHOW/SCENE).exists(),'Scene name occupied')
    project=next(SHOW.glob('*.geproject'))
    profile=project.with_suffix('.geproject.editor.json')
    check(read(profile)['startupSandbox'],'Sandbox')
    paths=[project,profile,*sorted((SHOW/'Assets/Scenes').rglob('*.gescene')),
           *sorted((SHOW/'Assets/Directional Lightmaps').glob('*.*')),
           *sorted((SHOW/'Assets/Reflection Visibility').glob('*.*')),
           *sorted((SHOW/'Assets/Materials/Sponza Day Cinematic').glob('*.*')),
           *[EDITOR,RELEASE/'assets/Shaders/pbr_cascade_shadow.frag',
             ROOT/'bin/Recovery/NightQ6/Release/GEngineEditor/GEngineEditor.exe',
             ROOT/'bin/DayCinematic/Release/GEngineEditor/GEngineEditor.exe',
             CINE/'scene-night-final/Sponza Night Cinematic.blend',CINE/'scene-night-final/recipe.json',
             CINE/'scene-night-final/build.json',CINE/'inspect-final/native-night-final-scene.json',
             LOG/'cinematic-2a/domain01/owners.json',LOG/'cinematic-2a/sites01/bindings.json',
             BISTRO/'mesh/mesh.json',BISTRO/'inputs/objects.bin',BISTRO/'survey/emit.json',
             BISTRO/'inputs/emitters.json',SOURCE/'night.json',EMBREE]]
    print('Checking',len(paths),'protected files',flush=True)
    files={str(p):sha(p) for p in paths}
    put(WORK/'baseline.json',dict(initialVolumeBytes=48708345856,now=room(),paths=files,
        existing=[p.relative_to(SHOW).as_posix() for p in SHOW.rglob('*') if p.is_file()]))
    print('Ordinary Editor',files[str(EDITOR)])

if __name__=='__main__': baseline()
