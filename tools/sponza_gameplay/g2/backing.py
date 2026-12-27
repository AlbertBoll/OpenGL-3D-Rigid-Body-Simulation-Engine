"""The two G2 streams store exact, separately hashed copies of five working geometry tables."""
from pathlib import Path
import hashlib,json,sys,io
W=Path(__file__).resolve().parents[3]/'logs/pre_editor/gameplay-g2'
BASE='Sponza Night Gameplay.gelm'
HIGH='Sponza Night Gameplay.gehf'
def read(p):return json.loads(p.read_bytes())
def digest(b):return hashlib.sha256(b).hexdigest()
def spans(key):
    s=read(W/'complete/structure.json')
    rec=read(W/key/'package.json')
    assert rec['config']==digest((W/'complete/structure.json').read_bytes())
    grid,tree=s['grid'],s['tree']
    off=56+grid[2]*4
    return {'linear.bin':(BASE,s['descriptor'],s['offset']*4),
            'prefix.bin':(HIGH,56,4*grid[10]),
            'suffix.bin':(HIGH,56+4*grid[11],4*(grid[2]-grid[11])),
            'tree.bin':(HIGH,off,tree[10]*4),
            'tail.bin':(HIGH,rec['highBytes']-40,8)}
def path(name):return W/('complete' if name=='tree.bin' else 'topology')/name
class Slice:
    def __init__(self,key,name):
        self.key=key
        self.name=name
    def read_bytes(self):
        resource,begin,n=spans(self.key)[self.name]
        p=W/self.key/resource
        assert p.resolve()==p and not p.stat().st_file_attributes&1024
        with p.open('rb') as fp:
            fp.seek(begin)
            data=fp.read(n)
        assert len(data)==n and digest(data)==read(W/'complete/structure.json')['files'][self.name]
        return data
    def open(self,mode):
        assert mode=='rb'
        return io.BytesIO(self.read_bytes())
def mount(streams,key):
    assert streams.W==W and key in ('package01','package02')
    if all(path(k).exists() for k in spans(key)):return
    assert (W/'retire-embedded.json').is_file()
    assert all(not path(k).exists() for k in spans(key))
    streams.part=lambda k:Slice(key,k)
def verify(key):
    from space import sha,guard
    assert guard()>40<<30
    rec=read(W/key/'package.json')
    for f,k in [(BASE,'gelm'),(HIGH,'gehf')]:
        p=W/key/f
        assert p.resolve()==p and sha(p)==rec[k]
        with p.open('rb') as fp:assert fp.read(8)==(b'GELM0009' if k=='gelm' else b'GEHF0001')
    for k in spans(key):
        original=path(k)
        raw=Slice(key,k).read_bytes()
        if original.exists():assert original.read_bytes()==raw
        yield original,'verified embedded G2 geometry',digest(raw)
if __name__=='__main__':
    from space import guard,retire,identity,write,sha
    action=sys.argv[1]
    if action in ['audit','retire']:
        assert read(W/'install01/manifest.json')['record']==sha(W/'package01/package.json')
        retire('embedded',list(verify('package01')),action=='retire')
        if action=='retire':assert len(list(verify('package01')))==5
    elif action=='restore':
        assert read(W/'install02/manifest.json')['record']==sha(W/'package02/package.json')
        items=list(verify('package02'))
        assert guard()>(40<<30)+sum(n for _,_,n in spans('package02').values())+(1<<20)
        s={}
        for p,_,h in items:
            assert p.resolve()==p and p.parent.resolve()==p.parent
            if not p.exists():
                data=Slice('package02',p.name).read_bytes()
                with p.open('xb') as fp:fp.write(data)
            assert sha(p)==h
            s[p.relative_to(W).as_posix()]=dict(identity=identity(p),sha256=h)
        assert len(list(verify('package02')))==5
        write(W/'rehydrated.json',s)
        print('Restored exact working tables',guard())
    else:
        assert action=='verify'
        print(list(verify(sys.argv[2])))
