"""Install only the new G2 streams. Last operation atomically replaces the sole G1 scene descriptor."""
import sys,os,zipfile,psutil,datetime
from pathlib import Path
from streams import *
from layout_input import MANIFEST,SCENE_PIN,PROBES,digest
from release import rollback_check
assert SHOW==Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
folder=Path('Assets/Directional Lightmaps')
directory=SHOW/folder
scene=SHOW/SCENE

def closed():
    assert g.room(4.21)>40<<30
    assert not any((p.info['name'] or '').lower().startswith(('gengineeditor','blender','resident','worker.exe','msbuild','cl.exe','link.exe'))
                   for p in psutil.process_iter(['name']))
    for p in [SHOW,SHOW/'Assets',directory,scene.parent.parent,scene.parent,scene]:
        assert p.resolve(strict=True)==p and not p.stat().st_file_attributes&1024
    assert scene.stat().st_nlink==1 and scene.name==NAME+'.gescene'
    assert read(PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox']
    view=read(scene)['view']
    assert read(scene)['sceneId']=='96dcf5ea39ca73fb' and view['reflectionVisibility']['sha256']==sha(SHOW/DEPTH)
    pin(SHOW/PROBES,read(W/'entry.json')['checked']['preview'])

def package_check(pack,probe,build,installed):
    assert pack.startswith('package') and probe.startswith('gltest') and build.startswith('build')
    assert all(t.isalnum() for t in (pack,probe,build))
    closed()
    rollback_check()
    pin(G1/'package3/manifest.json',MANIFEST)
    old=read(G1/'package3/manifest.json')
    archived=read(W/'entry.json')['archive']
    with zipfile.ZipFile(G1/archived['path']) as z:original=z.read(SCENE.as_posix())
    assert digest(original)==SCENE_PIN==old['files'][SCENE.as_posix()]
    cfg,src=current(not installed)
    for k,h in old['files'].items():
        if k!=SCENE.as_posix():pin(SHOW/k,h)
    for k,h in old['shared'].items():pin(SHOW/k,h)
    for p in [PROJECT,PROJECT.with_suffix('.geproject.editor.json')]:
        pin(p,read(G1/'baseline.json')['paths'][str(p)])
    status=read(W/build/'result.json')
    pin(g.EDITOR,status['editor'])
    pin(W/build/'products.json',status['products'])
    pin(W/build/'input.json',status['inputs'])
    for k,h in read(W/build/'input.json')['sources'].items():pin(ROOT/k,h)
    for k,h in read(W/build/'products.json').items():pin(ROOT/k,h)
    path=W/pack
    package=read(path/'package.json')
    pin(path/'bound.gescene',package['scene'])
    pin(G/'admitted.json',package['inputs'])
    assert package['source']==SCENE_PIN and package['config']==sha(T/'structure.json')
    for k,h in package['code'].items():pin(Path(k),h)
    for k,h in package['results'].items():pin(W/k/'result.json',h)
    initial=json.loads(original)
    assert initial['view'].pop('irradianceField')==package['archive']
    changed=read(path/'bound.gescene')
    assert changed['view'].pop('directionalLightmap')==dict(uri='project://'+(folder/BASE).as_posix(),sha256=package['gelm'])
    assert changed['view'].pop('lightingQuality')=='High Fidelity' and changed['view'].pop('lightingSha256')==package['body']
    assert initial==changed==read(G/'input.gescene')
    charge=read(W/probe/'cost.json')
    assert not charge['stop'] and not charge['code'] and charge['minimum']['device']>1260
    assert 'zero retained bytes' in (W/probe/'console.log').read_text()
    assert package['baseBytes']==cfg['baseFile'] and package['highBytes']==cfg['totalBytes']
    assert cfg['base']+cfg['depth']<=256*MiB and cfg['forecastFree']>1260*MiB
    files=old['files'].copy()
    files[SCENE.as_posix()]=package['scene']
    for n,key in [(BASE,'gelm'),(HIGH,'gehf')]:
        f=path/n
        dest=directory/n
        assert f.resolve()==f and f.stat().st_dev==directory.stat().st_dev and not f.stat().st_file_attributes&1024
        assert read(W/probe/'job.json')['files'][str(f)]==package[key]
        pin(f,package[key])
        assert dest.resolve()==dest and (folder/n).as_posix() not in files
        if installed or dest.exists():
            assert dest.samefile(f) and f.stat().st_nlink==2
            pin(dest,package[key])
        else:assert f.stat().st_nlink==1 and not os.path.lexists(dest)
        files[(folder/n).as_posix()]=package[key]
    if installed:pin(scene,package['scene'])
    with (path/HIGH).open('rb') as f:
        assert f.read(40)==b'GEHF0001'+bytes.fromhex(package['gelm'])
        f.seek(-32,2)
        assert f.read().hex()==package['body']
    record=dict(scene=SCENE.as_posix(),sceneId='96dcf5ea39ca73fb',files=files,shared=old['shared'],
                record=sha(path/'package.json'),package=pack,previous=SCENE_PIN,test=probe,build=build,
                driver=sha(Path(__file__)),charges=sha(W/probe/'charges.csv'),release=sha(W/build/'result.json'))
    return record,original

def run(mode,pack,probe,build,label):
    assert label.startswith('install') and label.isalnum() and mode in ('audit','apply','verify')
    out=W/label
    manifest=out/'manifest.json'
    ready=out/'installed.json'
    tmp=scene.with_name(scene.name+'.gameplay-g2.stage')
    check,original=package_check(pack,probe,build,mode=='verify')
    print('Checked',len(check['files']),len(check['shared']),check['previous'],check['files'][check['scene']],flush=True)
    if mode=='audit':return
    if mode=='apply':
        assert not ready.exists() and tmp.resolve()==tmp and tmp.parent==scene.parent
        if not out.exists():out.mkdir()
        if not manifest.exists():put(manifest,check)
        assert read(manifest)==check
        if not (out/'G1.gescene').exists():put(out/'G1.gescene',original)
        pin(out/'G1.gescene',SCENE_PIN)
        if not tmp.exists():
            with tmp.open('xb') as f:
                f.write((W/pack/'bound.gescene').read_bytes())
                f.flush()
                os.fsync(f.fileno())
        assert tmp.stat().st_nlink==1 and tmp.resolve()==tmp
        pin(tmp,check['files'][check['scene']])
        for n in (BASE,HIGH):
            src=W/pack/n
            dest=directory/n
            if not dest.exists():
                assert src.stat().st_nlink==1 and not os.path.lexists(dest)
                os.link(src,dest)
            assert src.samefile(dest) and src.stat().st_nlink==2
            pin(dest,check['files'][(folder/n).as_posix()])
        closed()
        pin(scene,SCENE_PIN)
        os.replace(tmp,scene)
        assert package_check(pack,probe,build,True)[0]==check
        put(ready,dict(identity=sha(manifest),current=sha(scene),free=g.room(),
                   time=datetime.datetime.now(datetime.timezone.utc).isoformat()))
    assert not tmp.exists() and read(manifest)==check
    pin(out/'G1.gescene',SCENE_PIN)
    assert read(ready)['identity']==sha(manifest) and read(ready)['current']==sha(scene)
    print('Verified',scene,read(ready),flush=True)
if __name__=='__main__':run(*sys.argv[1:])
