"""Preserve the superseded, G2-only first candidate against its final immutable streams.
Verify from the current pair alone or restore both previous resources into a new private folder."""
from space import *
import zlib
NAMES={'Sponza Night Gameplay.gelm':'gelm','Sponza Night Gameplay.gehf':'gehf'}
A=W/'package01'
B=W/'package02'
STORE=W/'provisional'
SHOW=Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
DEST=SHOW/'Assets/Directional Lightmaps'
UNIT=4*MiB

def pairing():
    old=load(A/'package.json')
    new=load(B/'package.json')
    assert new['earlier']==sha(A/'package.json')==load(W/'install01/manifest.json')['record']
    assert sha(B/'package.json')==load(W/'install02/manifest.json')['record']
    for k in ['install01','install02']:
        assert sha(W/k/'manifest.json')==load(W/k/'installed.json')['identity']
    assert load(W/'install02/installed.json')['current']==new['scene']==sha(SHOW/load(W/'install02/manifest.json')['scene'])
    for n,key in NAMES.items():
        p=B/n
        assert p.resolve()==p and p.stat().st_nlink==2 and p.samefile(DEST/n) and sha(p)==new[key]
        if (A/n).exists():
            assert identity(A/n)[1]==p.stat().st_size and sha(A/n)==old[key]
    return old,new

def process(mode,name=None):
    import numpy as np
    assert mode in ['archive','verify','retire','restore']
    free=guard()
    assert free>(40<<30)+(8*MiB if mode=='archive' else 0)
    old,new=pairing()
    untracked([W])
    if mode=='archive':STORE.mkdir()
    else:
        assert safe(STORE)==STORE
        record=load(STORE/'index.json')
        assert sha(A/'package.json')==record['original'] and sha(B/'package.json')==record['retained']
    if mode=='restore':
        assert name and name.isalnum() and free>(40<<30)+old['baseBytes']+old['highBytes']+MiB
        (W/name).mkdir()
    def xor(x,y):return np.bitwise_xor(np.frombuffer(x,'u1'),np.frombuffer(y,'u1')).tobytes()
    rows={}
    for n,key in NAMES.items():
        f=STORE/(n+'.xor.z')
        if mode=='archive':
            with f.open('xb') as fp,(A/n).open('rb') as a,(B/n).open('rb') as b:
                z=zlib.compressobj(5)
                for x in iter(lambda:a.read(UNIT),b''):
                    fp.write(z.compress(xor(x,b.read(len(x)))))
                    assert shutil.disk_usage(W).free>40<<30
                assert not b.read(1)
                fp.write(z.flush())
        else:assert sha(f)==record['files'][n]
        rows[n]=sha(f)
        digest=hashlib.sha256()
        target=(W/name/n).open('xb') if mode=='restore' else None
        try:
            d=zlib.decompressobj()
            with (B/n).open('rb') as retained,f.open('rb') as src:
                for fragment in iter(lambda:src.read(4096),b''):
                    data=d.decompress(fragment)
                    if not data:continue
                    original=xor(data,retained.read(len(data)))
                    digest.update(original)
                    if target:target.write(original)
                assert d.eof and not d.unused_data and not retained.read(1) and not d.flush()
            assert digest.hexdigest()==old[key]
        finally:
            if target:target.close()
        if target:assert sha(W/name/n)==old[key]
    if mode=='archive':
        with (STORE/'index.json').open('x') as f:json.dump(dict(original=sha(A/'package.json'),retained=sha(B/'package.json'),
                    files=rows,recovery=sha(Path(__file__))),f,indent=1)
    assert set(STORE.iterdir())=={STORE/(k+'.xor.z') for k in NAMES}|{STORE/'index.json'}
    print('Verified byte-exact prior G2 pair. Archive allocation',sum(identity(f)[-1] for f in STORE.iterdir()),guard())
    if mode in ['archive','retire']:
        assert pairing()==(old,new)
        retire('firstpair',[(A/n,'archived provisional G2 streams',old[key]) for n,key in NAMES.items()],mode=='retire')
        if mode=='retire':process('verify')
if __name__=='__main__':process(*sys.argv[1:])
