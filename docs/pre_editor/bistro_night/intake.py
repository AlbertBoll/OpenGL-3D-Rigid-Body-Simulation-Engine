from paths import *
import zipfile,subprocess
out=scratch('entry',3)
base=lab.parent/'gpu-residency'
result=read(base/'solution/result.json')
pins=read(base/'candidate/build.json')
sources={**pins['source'],'RigidBodySimulation/tests/EnvironmentProcessingChecks.h':result['test'],'GEngine.sln':result['solution']}
def git(*args):return subprocess.check_output(['git','-c','safe.directory=C:/dev/GEngine-pre-editor',*args],cwd=root)
assert git('branch','--show-current').strip()==b'pre-editor/refactor'
assert all(sha(root/k)==v for k,v in sources.items())
dest=read(root/'tools/runtime_assets.json')['files']
assert all(sha(release/'assets'/d)==sha(root/s) for d,s in dest.items())
files=set((root/k) for k in sources)
files.update(root/k for k in git('diff','--name-only','-z').decode().split('\0') if k)
files.update((release/'assets/Shaders').rglob('*.*'))
files.update(f for f in (release/'GEngineEditor').iterdir() if f.suffix.lower() in ('.exe','.dll'))
files.update(f for path in ('GEngine/src/Renderer','GEngine/include/GEngine/Renderer','GEngine/include/GEngine/Assets/Shaders','GEngine/src/Project','GEngine/src/Scene','GEngine/include/GEngine/Project') for f in (root/path).rglob('*.*'))
saved={f.relative_to(root).as_posix():sha(f) for f in sorted(files) if f.is_file()}
with zipfile.ZipFile(out/'installed-and-source.zip','x',zipfile.ZIP_DEFLATED,3) as z:
    for f in saved:z.write(root/f,f)
with zipfile.ZipFile(out/'installed-and-source.zip') as z:
    assert all(hashlib.sha256(z.read(f)).hexdigest()==h for f,h in saved.items())
write(out/'record.json',dict(installed=sha(editor),last=result['after'],source=sources,staged=len(dest),preserved=saved,free=room(),archive=sha(archive),target=sha(target),day=sha(day),head=git('rev-parse','HEAD').decode().strip(),index=git('diff','--cached','--name-only').decode()))
print('preserved',len(saved),'current pins',len(sources),'staged',len(dest))
