"""Archive only the superseded G2 placement attempts by exact XOR against the retained plans.
Run 'verify' to rehydrate in RAM or 'restore <new-folder>' for a new private copy."""
from space import *
import numpy as np,zlib

D=W/'placement-deltas'
first=('secondary2-clearance','secondary2-clearance2')
other=('cover01','cover02','cover03','cover04')
names=('roots.bin','nodes.bin','sites.bin')

def check(p,h):
    identity(p)
    assert sha(p)==h
    return h

def inputs():
    sources={
        'secondary2/direct.bin':load(W/'secondary2/outputs.json')['secondary2/direct.bin'],
        'baseplan/sites.npy':load(W/'baseplan/plan.json')['sites'],
        **{'cover05/'+k:load(W/'cover05/outputs.json')[k] for k in names}}
    for k,h in sources.items():check(W/k,h)
    expected={}
    for sub in first:
        b=load(W/sub/'preserved.json')
        for name in ['direct.bin','samples.bin']:expected[sub+'/'+name]=b[name][1]
    for sub in other:
        b=load(W/sub/'outputs.json')
        for name in names:expected[sub+'/'+name]=b[name]
    return sources,expected

def ref(k,size,roots):
    sub,name=k.split('/')
    if sub in first:
        if name=='direct.bin':return np.fromfile(W/'secondary2/direct.bin','u1',size)
        return np.load(W/'baseplan/sites.npy').view('u1').ravel()[:size]
    arr=np.fromfile(W/'cover05'/name,'u1')
    if name=='roots.bin':
        assert len(arr)==size
        return arr
    old=roots[sub]
    new=roots['cover05']
    assert np.array_equal(old[:,0],new[:,0])
    index=2 if name=='sites.bin' else 3
    c=old[:,index].astype('i8')
    n=new[:,index].astype('i8')
    assert size==c.sum()*24 and len(arr)==n.sum()*24
    # Align each independent subdivision tree. Surplus children use a zero predictor.
    row=np.repeat(np.arange(len(c)),c)
    child=np.arange(c.sum())-(c.cumsum()-c)[row]
    valid=child<n[row]
    result=np.zeros((c.sum(),24),'u1')
    result[valid]=arr.reshape((-1,24))[((n.cumsum()-n)[row]+child)[valid]]
    return result.ravel()

def go(action,destination=None):
    assert action in ('archive','verify','restore','retire')
    assert __debug__ and guard()>40<<30
    untracked([W])
    sources,expected=inputs()
    if action=='archive':
        assert guard()>(40<<30)+100*MiB
        D.mkdir()
    else:
        assert safe(D)==D
        saved=load(D/'proof.json')
        assert saved['sources']==sources and saved['originals']==expected
    if destination:
        assert action=='restore' and destination.isalnum() and guard()>(40<<30)+500*MiB
        out=W/destination
        out.mkdir()
    else:assert action!='restore'
    roots={'cover05':np.fromfile(W/'cover05/roots.bin','<u4').reshape(-1,5)}
    payload={}
    files=[]
    for k,h in expected.items():
        f=W/k
        chunk=D/(k.replace('/','-')+'.xor.z')
        if action=='archive':
            check(f,h)
            b=f.read_bytes()
            delta=np.frombuffer(b,'u1')^ref(k,len(b),roots)
            with chunk.open('xb') as fp:fp.write(zlib.compress(delta,5))
        if action!='archive':check(chunk,saved['deltas'][chunk.name])
        payload[chunk.name]=sha(chunk)
        delta=np.frombuffer(zlib.decompress(chunk.read_bytes()),'u1')
        b=(delta^ref(k,len(delta),roots)).tobytes()
        assert hashlib.sha256(b).hexdigest()==h
        if k.endswith('roots.bin'):roots[k.split('/')[0]]=np.frombuffer(b,'<u4').reshape(-1,5)
        if destination:
            (out/k).parent.mkdir(exist_ok=True)
            with (out/k).open('xb') as fp:fp.write(b)
            check(out/k,h)
        if f.exists():
            check(f,h)
            files.append((f,'archived G2 placement attempts',h))
    if action=='archive':
        with (D/'proof.json').open('x') as fp:json.dump(dict(sources=sources,originals=expected,deltas=payload),fp,indent=1)
    else:assert saved['deltas']==payload
    assert set(D.iterdir())=={D/k for k in payload}|{D/'proof.json'}
    print('Reconstructed',len(payload),'allocated',sum(identity(p)[-1] for p in D.iterdir()),'unarchived',len(files),'free',guard(),flush=True)
    if action in ('archive','retire'):
        assert len(files)==len(expected)
        assert inputs()==(sources,expected)
        retire('placementdrafts',files,action=='retire')
        if action=='retire':go('verify')
if __name__=='__main__':go(*sys.argv[1:])
