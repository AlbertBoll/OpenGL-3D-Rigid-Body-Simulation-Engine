"""Retire only redundant private G3 texture/mesh cache entries, audit first."""
from pathlib import Path
import sys,os,re,psutil
from evidence import HERE,ROOT,W,read,sha,pin,put,g,git
import space
assert space.W==W.parent/'gameplay-g2' and W==ROOT/'logs/pre_editor/gameplay-g3'
space.W=W
run=W/'study04'
private=run/'prefs'
normal=Path(os.environ['LOCALAPPDATA'])/'GEngine/Editor'
plan=W/'cache-audit.json'
receipt=W/'retire-g3cache.json'

def idle():
    assert not any((proc.info['name'] or '').lower()=='g3study.exe' for proc in psutil.process_iter(['name']))
    assert space.guard()>35<<30

def duplicates():
    idle()
    assert read(run/'exit.json')['code']==0 and (run/'complete.txt').is_file()
    assert normal.resolve(strict=True)==normal and normal==Path(read(W/'editor01/plan.json')['profile'])
    assert read(W/'editor01/cost.json')['preferencesRestored']
    for n,h in read(W/'editor01-profile/restored.json').items():pin(normal/n,h)
    pin(g.EDITOR,read(W/'build05/result.json')['editor'])
    for i in range(4,1,-1):
        assert read(W/f'study0{i}/cache.json')['previous']==f'study0{i-1}'
    selected={}
    retained=[]
    byId=set()
    space.untracked([private])
    for sub,ext in [('DerivedTextures-v1','gdt'),('DerivedMeshes-v1','gdm')]:
        folder=space.safe(private/sub)
        for item in sorted(folder.iterdir()):
            assert re.fullmatch(r'[0-9a-f]{64}\.'+ext,item.name) and item.parent==folder
            a=space.identity(item)
            assert a[0] not in byId and a[1]>32
            byId.add(a[0])
            other=normal/sub/item.name
            h=sha(item)
            key=item.relative_to(W).as_posix()
            if not other.is_file() or other.resolve()!=other or other.samefile(item) or sha(other)!=h:
                retained.append(key)
                continue
            selected[key]=dict(kind='private '+ext+' duplicate',identity=list(a),sha256=h)
    assert len(selected)+len(retained)==256
    idle()
    return dict(script=sha(Path(__file__)),helper=sha(Path(space.__file__)),files=selected,kept=retained)

def inspect(mode):
    assert mode in ('audit','apply')
    assert not receipt.exists()
    data=duplicates()
    if mode=='audit':put(plan,data)
    assert data==read(plan)
    print('Unmatched private entries retained',len(data['kept']),flush=True)
    def permitted():
        for rel,record in data['files'].items():
            path=W/rel
            assert path.parent in [private/'DerivedTextures-v1',private/'DerivedMeshes-v1']
            assert space.safe(path)==path and list(space.identity(path))==record['identity']
            yield path,record['kind'],record['sha256']
    idle()
    space.retire('g3cache',permitted(),mode=='apply')
    if mode=='apply':
        report=read(receipt)
        assert data['files']==report['files']
        for key,r in data['files'].items():
            assert not (W/key).exists()
            pin(normal/(W/key).relative_to(private),r['sha256'])
        assert all((W/k).is_file() for k in data['kept'])
        idle()
if __name__=='__main__':inspect(*sys.argv[1:])
