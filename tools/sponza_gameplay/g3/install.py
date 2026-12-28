"""Add one independent .gerc. Replace only the pinned single-link Showcase scene."""
import os,psutil,sys
from pathlib import Path
from bundle import RADIANCE
from evidence import W,ROOT,G2SCENE,SHOW,GAME,SCENE,PINS,g,sha,pin,read,digest,put,recovery


def idle():
    assert not any((p.info['name'] or '').lower().startswith(('gengineeditor','msbuild','resident','blender'))
                   for p in psutil.process_iter(['name']))


def install(label,package,test,build,previous=None):
    assert label.isalnum() and label.startswith('install') and not (W/label).exists()
    assert all(s.isalnum() and s.startswith(k) for s,k in [(package,'package'),(test,'gltest'),(build,'build')])
    idle()
    g.room()
    src=W/package
    record=read(src/'package.json')
    old=read(PINS)
    check=W/test
    assert read(check/'cost.json')['code']==0 and not read(check/'cost.json')['stop']
    assert read(check/'job.json')['files'][str(src/RADIANCE.name)]==record['files'][RADIANCE.as_posix()]
    for key in ('products.json','changes.json'):
        files=read(W/build/key)
        for k,h in (files['sources'] if key=='changes.json' else files).items():
            pin(ROOT/k,h)
    pin(g.EDITOR,read(W/build/'result.json')['editor'])
    pin(PINS,read(W/'entry.json')['base']['manifest'])
    pin(G2SCENE,old['files'][SCENE.as_posix()])
    assert record['source']==sha(G2SCENE)
    before=old
    if previous:
        assert previous.startswith('install') and previous.isalnum()
        before=read(W/previous/'manifest.json')
        pin(W/previous/'manifest.json',read(W/previous/'installed.json')['identity'])
        assert before['previous']==sha(PINS)
        assert before['shared']==old['shared']
        assert {k:h for k,h in before['files'].items() if k not in record['files']}=={
            k:h for k,h in old['files'].items() if k!=SCENE.as_posix()}
    for k,h in {**before['files'],**before['shared']}.items():pin(SHOW/k,h)
    for k,h in record['files'].items():
        pin(src/(RADIANCE.name if k==RADIANCE.as_posix() else 'bound.gescene'),h)
    current=read(src/'bound.gescene')
    assert current['view']['reflectionVisibility'].pop('radianceSha256')==sha(src/RADIANCE.name)
    assert current==read(G2SCENE)
    file=SHOW/RADIANCE
    staging=GAME.with_suffix('.g3-pending')
    extra=file.with_suffix('.g3-pending')
    assert all(p.resolve()==p and p.is_relative_to(SHOW) for p in (staging,GAME,file,extra))
    assert GAME.stat().st_nlink==1 and not os.path.lexists(staging) and not os.path.lexists(extra)
    out=W/label
    if previous:
        assert file.stat().st_nlink==1
        put(out/'prior.gescene',GAME.read_bytes())
        put(out/'prior.gerc',file.read_bytes())
        pin(out/'prior.gescene',before['files'][SCENE.as_posix()])
        pin(out/'prior.gerc',before['files'][RADIANCE.as_posix()])
    else:assert not os.path.lexists(file)
    put(out/'g2.gescene',G2SCENE.read_bytes())
    pin(out/'g2.gescene',sha(G2SCENE))
    manifest=dict(files={**old['files'],**record['files']},shared=old['shared'],scene=old['scene'],
                  sceneId=old['sceneId'],previous=sha(PINS),package=sha(src/'package.json'),build=build,
                  release=sha(W/build/'changes.json'),charges=sha(check/'charges.csv'),driver=sha(Path(__file__)),
                  rollback=recovery(),priorInstall=previous)
    put(out/'manifest.json',manifest)
    for p,x in ((extra,src/RADIANCE.name),(staging,src/'bound.gescene')):
        with p.open('xb') as f:
            f.write(x.read_bytes())
            f.flush()
            os.fsync(f.fileno())
        assert p.stat().st_nlink==1
        pin(p,sha(x))
    idle()
    assert GAME.stat().st_nlink==1
    pin(GAME,before['files'][SCENE.as_posix()])
    if previous:
        assert file.stat().st_nlink==1
        pin(file,before['files'][RADIANCE.as_posix()])
        os.replace(extra,file)
    else:extra.rename(file)
    try:os.replace(staging,GAME)
    except OSError:
        pin(file,sha(src/RADIANCE.name))
        if previous:
            with extra.open('xb') as f:f.write((out/'prior.gerc').read_bytes())
            pin(extra,before['files'][RADIANCE.as_posix()])
            os.replace(extra,file)
        else:file.rename(extra)
        raise
    for k,h in {**manifest['files'],**manifest['shared']}.items():pin(SHOW/k,h)
    put(out/'installed.json',dict(identity=sha(out/'manifest.json'),previous=sha(G2SCENE),
            current=sha(GAME),radiance=sha(file),count=len(manifest['files']),free=g.room()))
    print(read(out/'installed.json'))


if __name__=='__main__':
    install(*sys.argv[1:])
