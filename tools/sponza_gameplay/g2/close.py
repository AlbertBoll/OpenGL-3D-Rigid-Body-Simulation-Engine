"""Allocate once per local file identity. Keep the recovery and solver chains intact."""
from space import *

def finished():
    spec=load(W/'dgeo/admitted.json')
    for name in spec['jobs']:
        r=load(W/name/'result.json')
        assert r['count']==spec['storage']['counts'][name] and r['admitted']==sha(W/'dgeo/admitted.json')
        assert r['sites']==sha(W/name/'sites.npy') and r['plan']==spec['jobs'][name]
    return spec

def temporary():
    # This is CyclesTransport.render()'s overwritten final scratch buffer.
    # Never retire control views, pilot images, PNGs or any solver blocks.
    spec=finished()
    driver=ROOT/'tools/irradiance_bake/transport.py'
    assert sha(driver)==spec['pins'][str(driver)] and 'self.scratch / "radiance.exr"' in driver.read_text()
    for name in list(spec['jobs'])+['additional','variance','spread','priority','microextra','lastpass']:
        folder=W/name
        if not (folder/'result.json').exists():continue
        proof=load(folder/'result.json')
        for segment in proof['segments'].split('+'):
            assert re.fullmatch('[a-z]+[0-9]+',segment)
            d=W/segment
            f=d/'radiance.exr'
            if not f.exists() or not (d/'done.json').exists():continue
            assert load(d/'start.json')['plan']==name and load(d/'job.json')['kind']=='solve'
            assert load(d/'start.json')['inputs']==sha(W/'dgeo/admitted.json')
            for k,h in proof['records'][segment].items():assert sha(d/k)==h
            assert not list(transient(segment))
            with f.open('rb') as fh:assert fh.read(4)==b'\x76\x2f\x31\x01'
            yield f,'final Cycles camera scratch',sha(f)
    cache=safe(W/'optix-cache')
    assert sha(HERE/'guard.py')==spec['pins'][str(HERE/'guard.py')]
    for f in cache.iterdir():
        assert f.name in ('optix7cache.db','optix7cache.db-shm','optix7cache.db-wal')
        yield f,'G2 private OptiX compiler cache',sha(f)

def reserve():
    storage=finished()['storage']
    return storage['entryFloor']+storage['package']+storage['review']+storage['supplement']

def sparse_blocks(key):
    # Keep every original block at its own path. Compress only sparse,
    # completed G2 blocks if the outstanding reservation still needs room.
    floor=reserve()
    assert key.isalnum() and guard()<=floor
    candidates=[]
    untracked([W])
    for job in finished()['jobs']:
        record=load(W/job/'result.json')
        for segment in record['segments'].split('+'):
            assert re.fullmatch('[a-z]+[0-9]+',segment)
            d=safe(W/segment)
            assert sha(d/'timing.csv')==record['timing'][segment]
            with (d/'timing.csv').open() as fp:
                for row in csv.DictReader(fp):
                    f=d/(str(int(row['first']))+'.f32')
                    if f.stat().st_file_attributes&2048:continue
                    identity(f)
                    data=f.read_bytes()
                    assert len(data)==120*int(row['count']) and hashlib.sha256(data).hexdigest()==row['sha256']
                    zeros=data.count(bytes(120))*120
                    if zeros>len(data)//20:candidates.append((zeros,f,row['sha256']))
    for i in range(0,len(candidates),32):
        if guard()>floor:break
        batch=sorted(candidates,reverse=True)[i:i+32]
        assert all(sha(p)==h for _,p,h in batch)
        compact_files(key+str(i//32),[p for _,p,_ in batch])
        assert all(sha(p)==h for _,p,h in batch)

def totals():
    ledger={}
    events=Counter()
    files=Counter()
    for p in sorted([*W.glob('retire-*.json'),*W.glob('allocation-*.json')],key=lambda p:p.stat().st_mtime_ns):
        doc=load(p)
        measured=0
        for name,r in doc['files'].items():
            if 'identity' in r:
                prior=r['identity']; now=0; category=r['kind']
            else:
                prior=r['before']; now=r['after'][-1]
                assert r['before'][:2]==r['after'][:2]
                category='lossless NTFS compression'
            fid=prior[0]
            if fid in ledger:
                prev=ledger[fid]
                assert (prev[0],prev[1])==(r['sha256'],prior[-1]),(p,name,prev)
            ledger[fid]=(r['sha256'],now,prior[-1] if fid not in ledger else ledger[fid][2])
            measured+=prior[-1]-now
            events[category]+=prior[-1]-now
            files[category]+=1
        assert measured==doc.get('allocation',doc.get('savings')),(p,measured)
    assert sum(initial-after for _,after,initial in ledger.values())==sum(events.values())
    return dict(start=load(W/'entry.json')['startFree'],free=shutil.disk_usage(W).free,
                categories=events,counts=files,unique=len(ledger),removed=sum(remaining==0 for h,remaining,initial in ledger.values() if initial),
                measured=sum(events.values()))
if __name__=='__main__':
    mode,*args=sys.argv[1:]
    if mode=='temp':
        key,action=args
        assert action in ('audit','apply')
        retire(key,temporary(),action=='apply')
    elif mode=='sparse':sparse_blocks(args[0])
    elif mode=='objects':
        # Only when measured pending writes justify further lossless compression.
        assert guard()<=reserve()
        paths=[]
        for target in ['GEngine','GEngineEditor']:
            folder=safe(ROOT/'bin-int/Development/Release'/target)
            for p in folder.glob('*.obj'):
                if not p.stat().st_file_attributes&2048 and p.stat().st_size>32768:paths.append(p)
        compact_files(args[0],paths)
    else:assert mode=='stats'
    print(totals(),flush=True)
