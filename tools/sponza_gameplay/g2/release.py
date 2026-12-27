"""Build only the standard Release x64 Editor target, preserving G1 and shared payloads."""
import subprocess,time,sys,psutil
from pathlib import Path
from layout_input import W,G1,ROOT,SHOW,SCENE,g,pin,read,sha,put,POLICY,MiB
from preserve import files

def rollback_check():
    snapshot=read(W/'entry.json')
    for k,h in snapshot['releaseHashes'].items():
        pin(ROOT/snapshot['release'][k],h)
    pin(POLICY,snapshot['original'][POLICY.relative_to(ROOT).as_posix()])
    pin(G1/snapshot['archive']['path'],snapshot['archive']['sha256'])

def build(label):
    assert label.isalnum() and label.startswith('build') and not (W/label).exists()
    rollback_check()
    assert not any((i.info['name'] or '').lower().startswith(('msbuild','gengineeditor','blender','resident','cl.exe','link.exe')) for i in psutil.process_iter(['name']))
    out=W/label
    exe=Path('C:/Program Files/Microsoft Visual Studio/2022/Community/MSBuild/Current/Bin/amd64/MSBuild.exe')
    args=[str(exe),'GEngine.sln','/t:GEngineEditor','/p:Configuration=Release','/p:Platform=x64','/m:2','/nr:false']
    pbr='GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag'
    sources={k:sha(ROOT/k) for k in [pbr,'GEngine/src/Renderer/StaticLightingStorage.h',
          'GEngine/src/Renderer/DirectionalLightmap.inl','GEngine/src/Renderer/FrameSubmission.cpp',
          'GEngine/src/Renderer/StaticLightingPolicy.h','GEngine/src/Renderer/StaticLightingDevice.h',
          'GEngine/src/Renderer/HighFidelityLighting.inl','GEngine/src/Project/SceneDocumentResources.cpp',
          'GEngine/src/Renderer/ReflectionVisibility.inl','GEngine/src/Core/GpuMemoryBudget.cpp',
          'GEngineEditor/GEngineEditor.vcxproj','GEngine/GEngine.vcxproj','tools/runtime_assets.json']}
    original=read(W/'entry.json')['releaseHashes']
    shared={}
    for path in files():
        assert path==path.resolve()
        rel=path.relative_to(ROOT).as_posix()
        if path.stat().st_nlink!=1:
            assert path.suffix.lower() not in ('.exe','.lib') and path.name!='pbr_cascade_shadow.frag'
            pin(path,original[rel])
            shared[rel]=[original[rel],path.stat().st_ino]
    put(out/'input.json',dict(sources=sources,cmd=args,msbuild=sha(exe),shared=shared,free=g.room(4.21)))
    start=time.monotonic()
    with (out/'msbuild.log').open('xb') as log:
        proc=subprocess.Popen(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
        while proc.poll() is None:
            if g.shutil.disk_usage(ROOT).free<=35*g.GiB or psutil.virtual_memory().available<600*MiB:
                proc.terminate()
                proc.wait()
                raise RuntimeError('Build headroom')
            try:proc.wait(timeout=.5)
            except subprocess.TimeoutExpired:pass
    print((out/'msbuild.log').read_text(errors='replace')[-1300:])
    assert proc.returncode==0
    for rel,(h,ino) in shared.items():
        pin(ROOT/rel,h)
        assert (ROOT/rel).stat().st_ino==ino
    for k,h in sources.items():pin(ROOT/k,h)
    pin(g.RELEASE/'assets/Shaders/pbr_cascade_shadow.frag',sources[pbr])
    products={p.relative_to(ROOT).as_posix():sha(p) for p in files()}
    assert set(products)==set(original)
    put(out/'products.json',products)
    rollback_check()
    put(out/'result.json',dict(seconds=time.monotonic()-start,changed=[k for k,v in products.items() if v!=original[k]],
          editor=sha(g.EDITOR),inputs=sha(out/'input.json'),products=sha(out/'products.json'),msbuild=sha(out/'msbuild.log'),
          shared=len(shared),free=g.room()))
    print(read(out/'result.json'))
if __name__=='__main__':build(*sys.argv[1:])
