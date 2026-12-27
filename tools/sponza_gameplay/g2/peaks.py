"""Plan an equal-weight tail refinement across every population, including CPU contacts."""
from encode import *
import contextlib,io
TARGETS={'priority':(spread.GROUPS,3842701),'microextra':(['microplan'],3842707)}
REVIEW=80*MiB
RULE='peak >= .05 and 2*peak > Y'
POST='8d9356cbfc9a2c51374637a7ef3c17ec42c44f4fab64e16b6fd90f7cb3b41f10'
PLANNER=Path(__file__)

def records(groups):
    return {k:sha(W/k/'result.json') for k in [*groups,'additional','variance','spread']}

def candidates(groups):
    evidence={}
    rows=[];pos=[];idx=[];counts=[]
    offset=0
    for name in groups:
        a,xyz=load(name) if name=='microplan' else spread.combined(name)
        ix=np.flatnonzero((a[:,29]>=.05)&(2*a[:,29]>a[:,27]))
        count=np.ones(len(ix),'<i4')
        if name!='microplan':
            for folder in ['averages','bandmean']:
                with np.load(W/folder/name/'averages.npz') as z:assert not np.intersect1d(z['index'],ix).size
            r=read(W/'spread/plan.json')['evidence'][name]
            with np.load(W/'spread/origins.npz') as z:
                _,i,j=np.intersect1d(ix,z['index'][r['start']:r['start']+r['size']],return_indices=True)
                if len(i):count[i]+=np.bincount(z['id'][z['train']])[r['start']+j].astype('<i4')
        rows.append(a[ix]);pos.append(xyz[ix]);idx.append(ix.astype('<i4'));counts.append(count)
        evidence[name]=dict(start=offset,size=len(ix),total=float(a[:,27].sum(dtype=float)),
                            previous=int(count.sum()),repeated=int(np.count_nonzero(count>1)))
        print(name,evidence[name],flush=True)
        offset+=len(ix)
        del a,xyz
    return evidence,dict(original=np.vstack(rows),xyz=np.vstack(pos),index=np.concatenate(idx),weight=np.concatenate(counts))

def check(key):
    groups,seed=TARGETS[key]
    dest=W/key
    spec=read(dest/'plan.json')
    assert spec['sensorSeed']==seed and spec['selector']==sha(PLANNER)
    assert spec['control']==POST==sha(W/'post02/integrity.json')
    assert spec['origins']==sha(dest/'origins.npz') and spec['sites']==sha(dest/'sites.npy')
    assert spec['supplement']==doc['source']==sha(G/'source.json') and spec['threshold']==RULE
    assert spec['proof']==records(groups) and spec['cpu']==(key=='microextra')
    assert spec['count']==spec['held']+spec['extra']
    return spec

def schedule():
    assert all(not (W/k).exists() for k in TARGETS)
    assert sha(W/'post02/integrity.json')==POST
    assert streams.g.room(4.21)>40<<30
    old=read(W/'package01/package.json')
    assert old['inputs']==sha(G/'admitted.json') and doc['go']
    for k,h in old['code'].items():pin(Path(k),h)
    for k,h in old['results'].items():pin(W/k/'result.json',h)
    storage=doc['storage']
    # Previous full desktop runs used <60 MB each. No new Release build,
    # control images or compatibility captures. Same solver scratch maximum.
    previous=sum(p.stat().st_size for d in ('variance','additional','averages','bandmean','bonus001',
          'band001','spread','refined','disperse001') for p in (W/d).rglob('*') if p.is_file())
    inputs={}
    for key,(groups,seed) in TARGETS.items():
        rng=np.random.default_rng(seed+109)
        evidence,src=candidates(groups)
        sample=[]
        for r in evidence.values():
            sample.extend(r['start']+rng.choice(r['size'],min(128,r['size']),replace=False))
        fit=np.repeat(np.arange(len(src['weight']),dtype='<i4'),63)
        held=np.repeat(np.array(sample,'<i4'),64)
        ids=np.r_[fit,held]
        order=rng.permutation(len(ids))
        inputs[key]=dict(groups=groups,evidence=evidence,seed=seed,extra=len(fit),held=len(held),
                         origins=dict(id=ids[order],train=order<len(fit),**src))
    rows=sum(r['extra']+r['held'] for r in inputs.values())
    assert rows==216919 and sum(r['extra'] for r in inputs.values())==2921*63
    pending=149*rows+12*MiB
    free=streams.g.room(4.21)
    peak=pending+max(storage['package']+REVIEW,storage['solveTemporary'])
    disk=dict(previous=previous,additional=pending,package=storage['package'],entry=free,review=REVIEW,
              scratch=storage['solveTemporary'],forecast=free-peak)
    print('Updated remaining writes',disk,flush=True)
    assert previous+pending<storage['supplement'] and free-peak>storage['entryFloor']
    for key,r in inputs.items():
        out=W/key
        out.mkdir()
        src=r['origins']
        np.savez(out/'origins.npz',**src)
        with contextlib.redirect_stdout(io.StringIO()):
            plan(out,src['xyz'][src['id']],threshold=RULE,extra=r['extra'],held=r['held'],disk=disk,
                 origins=sha(out/'origins.npz'),sensorSeed=r['seed'],supplement=doc['source'],selector=sha(PLANNER),
                 cpu=key=='microextra',evidence=r['evidence'],control=POST,proof=records(r['groups']))
        print(key,check(key)['count'],sha(out/'plan.json'))
if __name__=='__main__':
    assert sys.argv[1:]==['schedule']
    schedule()
