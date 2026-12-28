"""Local G3 records. Recheck the published inputs without updating older manifests."""
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import zipfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'g2'))
import layout_input as g2
from layout_input import ROOT, SHOW, SCENE, G1, DAY, g, sha, pin, read, digest
G2 = g2.W
W = G2.parent/'gameplay-g3'
BASE = '6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31'
TAG = 'pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint'
GAME = SHOW/SCENE
G2SCENE = G2/'package02/bound.gescene'
PINS = G2/'install02/manifest.json'
PRODUCTS = G2/'buildpublication/products.json'
CHECKPOINT = ROOT/'pre-editor-checkpoints/stage-3c-sponza-night-gameplay-g2-checkpoint.json'
assert __debug__ and W.resolve()==W and ROOT==Path('C:/dev/GEngine-pre-editor')
assert SHOW.resolve()==SHOW


def put(p, value):
    assert W in p.parents and p.resolve()==p
    p.parent.mkdir(parents=True, exist_ok=True)
    with p.open('xb') as f:
        if not isinstance(value, (bytes, bytearray)):
            value=(json.dumps(value, indent=1, allow_nan=False, default=lambda x:
                              x.as_posix() if isinstance(x,Path) else x.tolist())+'\n').encode()
        f.write(value)


def git(*args):
    return subprocess.check_output(['git','-c','safe.directory='+ROOT.as_posix(),*args], cwd=ROOT)


def blocks():
    completed = {}
    for name, h in read(G2/'package02/package.json')['results'].items():
        folder = G2/name
        pin(folder/'result.json',h)
        rec = read(folder/'result.json')
        n = pos = 0
        total = hashlib.sha256()
        for part in rec['segments'].split('+'):
            d = G2/part
            pin(d/'timing.csv',rec['records'][part]['timing.csv'])
            with (d/'timing.csv').open() as f:
                for row in csv.DictReader(f):
                    assert int(row['first'])==pos
                    raw = (d/f'{pos}.f32').read_bytes()
                    assert digest(raw)==row['sha256'] and len(raw)==int(row['count'])*120
                    total.update(raw)
                    pos += int(row['count'])
                    n += 1
        assert total.hexdigest()==rec['solved'] and pos==rec['count'] and n==rec['blocks']
        completed[name]=dict(blocks=n,sha256=total.hexdigest())
    assert sum(v['blocks'] for v in completed.values())==1933
    return dict(Day=g2.blocks(),Gameplay=completed)


def recovery():
    original = read(G2/'entry.json')
    pin(G1/original['archive']['path'],original['archive']['sha256'])
    products = read(PRODUCTS)
    assert len(products)==337
    for k,h in original['releaseHashes'].items():
        pin(ROOT/original['release'][k],h)
    delta = G2.parent/'gameplay-g2-publication/reviewed-release-delta.zip'
    with zipfile.ZipFile(delta) as z:
        assert len(z.namelist())==3
        for k,h in products.items():
            if k in z.namelist():
                assert digest(z.read(k))==h
            else:
                assert original['releaseHashes'][k]==h
    return dict(products=sha(PRODUCTS),delta=sha(delta),archive=original['archive']['sha256'])


def base():
    assert git('rev-parse','HEAD').strip().decode()==BASE
    assert git('branch','--show-current').strip()==b'pre-editor/refactor'
    assert git('rev-parse','refs/tags/'+TAG).strip()==b'657562f3779f880db5f444c1090cdf374ed9d5ec'
    assert git('rev-parse',TAG+'^{commit}').strip().decode()==BASE
    assert not git('diff','--cached','--name-only')
    assert sha(CHECKPOINT)==digest(git('show','HEAD:'+CHECKPOINT.relative_to(ROOT).as_posix()))
    pin(PINS,'138b2b43e917951e7dfbca0bb52b58f77e74583cff65ec60a84a1ce68d96626d')
    manifest = read(PINS)
    pin(G2SCENE,manifest['files'][SCENE.as_posix()])
    assert read(G2SCENE)['sceneId']=='96dcf5ea39ca73fb'
    members = {**manifest['files'],**manifest['shared']}
    for rel,h in members.items():
        if rel!=SCENE.as_posix():
            pin(SHOW/rel,h)
    for suffix in ('gelm','gehf'):
        f='Sponza Night Gameplay.'+suffix
        assert (SHOW/'Assets/Directional Lightmaps'/f).samefile(G2/'package02'/f)
    assert (G2SCENE.stat().st_size, GAME.stat().st_nlink)==(126002,1)
    return dict(checkpoint=sha(CHECKPOINT),scene=sha(G2SCENE),manifest=sha(PINS),
                resources=len(members)-1,recovery=recovery(),solvers=blocks())


def entry():
    assert not (W/'entry.json').exists()
    initial = g.room()
    board = subprocess.check_output(['nvidia-smi','--query-gpu=name,driver_version,memory.total,memory.free',
                                     '--format=csv,noheader']).decode().strip()
    modified = {p:sha(ROOT/p) for p in git('diff','--name-only').decode().splitlines()}
    assert len(modified)==7
    paths = git('ls-files','--others','--exclude-standard','-z').split(b'\0')[:-1]
    old = sorted(x for x in paths if not x.startswith(b'tools/sponza_gameplay/g3/'))
    result = base()
    pin(GAME,result['scene'])
    for k,h in read(PRODUCTS).items():
        pin(ROOT/k,h)
    pin(g.EDITOR,'3793d7fdd0e1c476137c1a830543deb88d80fe33df1a88f8704a6c4b04fd24db')
    for rel,h in read(CHECKPOINT)['production_sha256'].items():
        pin(ROOT/rel,h)
    earlier = {}
    for f in (SHOW/SCENE.parent).glob('*.gescene'):
        earlier[f.name]=sha(f)
    target = G2/'arcade01'
    pin(target/'paving.exr',read(target/'crop.json')['file'])
    put(W/'entry.json',dict(base=result,modified=modified,scenes=earlier,untracked=len(old),
        originalPaths=digest(b'\0'.join(old)),board=board,free=initial,atStart=67458637824,
        crop={n:sha(target/n) for n in ['paving.exr','packed.json','measurement.json','crop.json']}))
    print(len(old), board, initial, len(earlier), result, flush=True)


if __name__=='__main__':
    entry()
