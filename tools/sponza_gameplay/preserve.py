"""Snapshot the exact ordinary Release entry and shader sources before the G1 build."""
from gameplay import *
import subprocess

PRODUCTION=['GEngine/src/Renderer/ReflectionVisibility.h','GEngine/src/Renderer/ReflectionVisibility.inl',
            'GEngine/src/Renderer/FrameSubmission.cpp','GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag']
BACKUP=WORK/'entry'

def files():
    return [EDITOR,*EDITOR.parent.glob('*.dll'),*RELEASE.glob('GEngine*/GEngine*.lib'),
           *[p for p in (RELEASE/'assets').rglob('*') if p.is_file()]]

def preserve():
    room()
    check(not BACKUP.exists(),'Snapshot occupied')
    check(sha(EDITOR)==read(WORK/'baseline.json')['paths'][str(EDITOR)],'Release changed')
    pins={}
    for p in files()+[ROOT/k for k in PRODUCTION]:
        check(p.resolve()==p,'Indirect file')
        if p in [ROOT/k for k in PRODUCTION]:check(p.stat().st_nlink==1,'Source link')
        rel=p.relative_to(ROOT)
        dest=BACKUP/rel
        h=sha(p)
        put(dest,p.read_bytes())
        pin(dest,h)
        pins[rel.as_posix()]=h
    put(BACKUP/'entry.json',pins)
    print('Preserved',len(pins),room())

def run_build(name):
    out=fresh(name)
    for k,h in read(BACKUP/'entry.json').items():pin(BACKUP/k,h)
    check(not any((p.info['name'] or '').lower().startswith(('gengineeditor','blender','msbuild','resident'))
                  for p in psutil.process_iter(['name'])),'Concurrent Editor, render or build')
    exe=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/MSBuild/Current/Bin/amd64/MSBuild.exe')
    args=[str(exe),'GEngine.sln','/t:GEngineEditor','/p:Configuration=Release','/p:Platform=x64','/m:2','/nr:false']
    pins={p:sha(ROOT/p) for p in PRODUCTION}
    put(out/'input.json',dict(cmd=args,sources=pins,free=room(4.21)))
    with (out/'msbuild.log').open('xb') as f:
        proc=subprocess.Popen(args,cwd=ROOT,stdout=f,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
        while proc.poll() is None:
            if shutil.disk_usage(ROOT).free<35*GiB:
                proc.terminate()
                raise RuntimeError('Space guard')
            try:proc.wait(timeout=2)
            except subprocess.TimeoutExpired:pass
    print((out/'msbuild.log').read_text(errors='replace')[-990:])
    check(proc.returncode==0,'Build failed')
    for p,h in pins.items():pin(ROOT/p,h)
    pin(RELEASE/'assets/Shaders/pbr_cascade_shadow.frag',pins[PRODUCTION[-1]])
    put(out/'products.json',{p.relative_to(ROOT).as_posix():sha(p) for p in files()})
    print(sha(EDITOR))

if __name__=='__main__':
    if len(sys.argv)==1: preserve()
    else:run_build(sys.argv[1])
