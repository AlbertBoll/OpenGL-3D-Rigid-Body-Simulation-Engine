"""Copy the reviewed runtime and projects to a private tree, with exclusive manifests."""
from common import *
P=L/'private'
home=P/'user'
prefs=home/'AppData/Local/GEngine/Editor'
frag=Path('assets/Shaders/pbr_cascade_shadow.frag')
exe=Path('GEngineEditor/GEngineEditor.exe')
def duplicate(name,src,dest,skip=()):
    t=time.time()
    assert dest.resolve()==dest
    dest.mkdir(parents=True)
    entries={}
    for f in src.rglob('*'):
        assert f.resolve()==f
        if not f.is_file() or f.relative_to(src) in skip:continue
        q=dest/f.relative_to(src)
        room(f.stat().st_size+(500<<20))
        q.parent.mkdir(parents=True,exist_ok=True)
        assert not q.exists()
        shutil.copyfile(f,q)
        h=sha(q)
        assert h==sha(f)
        entries[q.relative_to(P).as_posix()]=[str(f),h,q.stat().st_size]
    write(L/(name+'-copies.json'),entries)
    print(name,len(entries),sum(r[2] for r in entries.values()),round(time.time()-t,1),room(),flush=True)
def setup():
    duplicate('Temple',U,P/'Temple')
    original=read(F/'inventory.json')['project']
    assert all(sha(P/'Temple'/f)==h for f,h in original.items())
    for folder in (prefs,home/'AppData/Roaming',home/'Temp'):folder.mkdir(parents=True)
    duplicate('release',root/'bin/Development/Release'/'assets',P/'Release/assets',[Path('Shaders/pbr_cascade_shadow.frag')])
    dlls={}
    for f in (root/'bin/Development/Release/GEngineEditor').glob('*.dll'):
        q=P/'Release/GEngineEditor'/f.name
        q.parent.mkdir(exist_ok=True)
        shutil.copyfile(f,q)
        h=sha(q)
        assert sha(f)==h
        dlls[q.relative_to(P).as_posix()]=[str(f),h,q.stat().st_size]
    write(L/'dlls-copies.json',dlls)
def showcase():
    duplicate('Showcase',A,P/'Showcase')
    p=read(projects['Bistro'][0])
    p['startupScene']='project://'+projects['Bistro'][1].relative_to(A).as_posix()
    write(P/'Showcase/Bistro.geproject',p)
if __name__=='__main__':
    for s in sys.argv[1:]:{'setup':setup,'showcase':showcase}[s]()
