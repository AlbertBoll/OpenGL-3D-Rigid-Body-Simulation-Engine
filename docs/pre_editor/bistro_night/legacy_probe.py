"""Matched checks on the ordinary executable preserved before Night and the new Release."""
from paths import *
import zipfile
from pathlib import PurePosixPath

old=lab/'preNight'
exe=editor.relative_to(release)
showcase=lab.parent/'renderer-perf/Showcase'
temple=Path('C:/dev/GEngine-LocalProjects/SunTempleDelivery')
projects={'S':showcase/'Lighting SeriesSponza.geproject',
          'B':showcase/'Frontage Study.geproject','T':temple/'BakedHall.geproject'}
settings=['display.txt','imgui.ini','scene-views.txt','ui-scale.txt']
prior=lab.parent/'renderer-perf/remedy/original'
ddc=['DerivedMeshes-v1','DerivedTextures-v1']
def baseline():
    out=scratch(old.name,5)
    intake=read(lab/'entry/record.json')
    assert intake['installed']==intake['preserved'][editor.relative_to(root).as_posix()]
    files=read(root/'tools/runtime_assets.json')['files']
    assert len(files)==intake['staged']==304
    local=[release/'assets'/k for k in files]
    local+=[f for f in editor.parent.iterdir() if f.suffix.lower() in ('.exe','.dll')]
    preserved={}
    with zipfile.ZipFile(lab/'entry/installed-and-source.zip') as z:
        for f in local:
            ref=f.relative_to(root).as_posix()
            rel=f.relative_to(release)
            dest=out/'Release'/rel
            assert f.resolve()==f and dest.resolve()==dest and not dest.exists()
            dest.parent.mkdir(exist_ok=True,parents=True)
            if ref in intake['preserved']:
                data=z.read(ref)
                assert hashlib.sha256(data).hexdigest()==intake['preserved'][ref]
                dest.write_bytes(data)
            else:
                # Unmodified non-shader runtime inputs remain shared.
                assert f.is_relative_to(release/'assets') and f.parent.name!='Shaders'
                source=root/files[f.relative_to(release/'assets').as_posix()]
                assert sha(source)==sha(f)
                os.link(f,dest)
            preserved[rel.as_posix()]=sha(dest)
    assert preserved[exe.as_posix()]==intake['installed']
    write(out/'baseline.json',dict(exe=intake['installed'],files=preserved,intake=sha(lab/'entry/record.json')))
    print('Verified',len(preserved),'installed files, Editor',intake['installed'],flush=True)

def startup():
    source='tools/runtime_assets.json'
    assert sha(root/source)==read(lab/'entry/record.json')['preserved'][source]
    names=read(root/source)['startup']['GEngineEditor']
    relative=Path('assets/startup/GEngineEditor.txt')
    path=old/'Release'/relative
    sibling=release/relative
    assert sibling.read_text().splitlines()==['GENGINE_STARTUP_ASSETS_V1 GEngineEditor',*names]
    assert len(names)==7 and path.resolve()==path and not path.exists()
    assert all(sha(old/'Release/assets'/k)==sha(release/'assets'/k) for k in names)
    path.parent.mkdir()
    shutil.copyfile(sibling,path)
    write(old/'startup.json',dict(manifest=sha(root/source),startup=sha(path),files=names))
    print('Intake startup manifest matches all seven dependencies')

def register(key):
    project=projects[key]
    scene=project.parent/read(project)['startupScene'][10:]
    assert project.resolve()==project and scene.resolve()==scene and scene.is_relative_to(project.parent)
    view=read(scene)['view']
    assert view['msaaSamples']==4 and view['shadowQuality']=='High'
    assert set(view['toneMapping'].values())=={'AgX'}
    pins={str(f):sha(f) for f in (scene,project)}
    for name in ['reflectionVisibility','directionalLightmap']:
        f=project.parent/view[name]['uri'][10:]
        assert f.resolve()==f and sha(f)==view[name]['sha256']
        pins[str(f)]=sha(f)
    if key in 'SB':
        history=read(lab.parent/('gpu-residency/obsCandidateFinal'+key+'.json'))
        assert history['project']==sha(project) and history['scene']==sha(scene)
        assert view['lightingQuality']=='High Fidelity'
        companion=f.with_suffix('.gehf')
        assert companion.resolve()==companion
        pins[str(companion)]=sha(companion)
    else:
        assert not view.get('lightingSha256') and project.name=='BakedHall.geproject'
    out=scratch('legacy'+key,4)
    hashes={k:sha(prior/k) for k in settings if (prior/k).is_file()}
    record=dict(scene=scene,project=project,hashes=pins,settings=hashes,view=view)
    write(out/'record.json',record)
    print(key,scene.name,view.get('lightingQuality','original baked map'),flush=True)

def seed(key):
    import psutil
    assert key in projects and key!='T'
    assert not any((p.info['name'] or '').lower()=='gengineeditor.exe' for p in psutil.process_iter(['name']))
    folder=lab/('legacy'+key)
    base=lab/'Home' if key=='B' else lab.parent/'gpu-residency/ReviewHome'
    pairs=[]
    for part in ddc:
        sub=Path('AppData/Local/GEngine/Editor')/part
        dest=folder/'Home'/sub
        assert (base/sub).resolve()==base/sub and dest.resolve()==dest and not dest.exists()
        dest.mkdir(parents=True)
        for src in (base/sub).iterdir():
            if src.suffix not in ('.gdm','.gdt'):continue
            assert src.resolve()==src and src.is_file() and len(src.stem)==64
            pairs.append((src,dest/src.name))
    # The disk cache opens an existing entry read-only. Cache admission,
    # replacement and eviction operate on distinct directory entries.
    pins={}
    for src,dest in pairs:
        assert src.drive==dest.drive=='C:' and src.is_relative_to(lab.parent) and not dest.exists()
        os.link(src,dest)
        assert dest.samefile(src)
        pins[str(src)]=sha(src)
    write(folder/'seed.json',pins)
    print('Warm cache',key,len(pairs),room()/2**30,flush=True)

def run(tag,which,key,seconds='18'):
    import workspace,measure
    assert key in projects and which in ('intake','installed')
    control=read(old/'baseline.json')
    app=old/'Release'/exe if which=='intake' else editor
    assert app.resolve()==app and app.is_relative_to(root) and app.is_file()
    changed={}
    for name,h in control['files'].items():
        f=app.parent.parent/PurePosixPath(name)
        if sha(f)!=h:changed[name]=sha(f)
    if which=='intake':assert not changed
    else:assert set(changed)=={exe.as_posix(),'assets/Shaders/display.comp','assets/Shaders/pbr_cascade_shadow.frag'}
    assert sha(app.parent.parent/'assets/startup/GEngineEditor.txt')==read(old/'startup.json')['startup']
    record=read(lab/('legacy'+key)/'record.json')
    assert all(sha(prior/k)==v for k,v in record['settings'].items())
    assert len(record['settings'])>=3
    builtin=measure.capture
    def picture(pid,out):
        # Require the maximized workspace both during measurement and for
        # the second independent visual reading.
        h,b=measure.window(pid)
        if not h:return
        u=measure.u
        builtin(pid,out)
        first=out/'editor.png'
        if first.is_file():first.rename(out/'workspace.png')
        assert u.IsZoomed(h) and (b.right,b.bottom)==(2560,1360)
        time.sleep(3)
        if measure.window(pid)[0]==h and u.IsZoomed(h):builtin(pid,out)
        if first.is_file():first.rename(out/'maximized.png')
    def fresh(reset):
        # Isolate the legacy cache, recents and layout from the Night review.
        original=workspace.lab
        try:
            workspace.lab=lab/('legacy'+key)
            # workspace.profile finds the original layout relative to its own
            # lab. Seed settings explicitly in this deeper test directory.
            base=workspace.lab/'Home/AppData/Local/GEngine/Editor'
            assert base.resolve()==base and base.is_relative_to(lab)
            base.mkdir(exist_ok=True,parents=True)
            for k in record['settings']:shutil.copyfile(prior/k,base/k)
            e,prefs=workspace.profile(False)
            assert all(sha(prefs/k)==v for k,v in record['settings'].items())
            return e,prefs
        finally:workspace.lab=original
    measure.capture=picture
    measure.editor=app
    measure.profile=fresh
    measure.measure(tag,'ordinary','legacy'+key,'unused','all',seconds,maximize=True)
    out=lab/tag
    result=read(out/'run.json')
    assert result['exe']==sha(app) and result['config']==sha(projects[key])
    write(out/'pair.json',dict(control=sha(old/'baseline.json'),project=sha(lab/('legacy'+key)/'record.json'),
        key=key,which=which,changes=changed,settings=record['settings'],script=sha(__file__),runner=sha(measure.__file__)))
    print(key,which,tag,result['exe'],'disk GiB',room()/2**30)

if __name__=='__main__':
    if sys.argv[1]=='prepare':
        baseline()
        startup()
        for k in projects:register(k)
    elif sys.argv[1]=='seed':
        for k in sys.argv[2:]:seed(k)
    elif sys.argv[1]=='run':run(*sys.argv[2:])
    else:raise ValueError('choose prepare, seed or run')
