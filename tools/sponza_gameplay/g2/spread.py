"""Allocate the last samples by measured dispersion, including multi-path peaks on the housings."""
from collect import *
import variance,contextlib,io
FOLDER=W/'spread'
RESULT=W/'refined'
SEED=3378629
LIMIT=.15
PLANNER=Path(__file__)
GROUPS=['baseflow','cellplan','coverflow','planes']
def schedule():
    band=variance.accepted()
    probe=read(variance.OUT/'assessment.json')
    assert any(r['unselectedPeak']['mean']>1. for r in probe['groups'])
    assert not FOLDER.exists()
    assert load('microplan')[0][:,28].max()<=LIMIT
    original=[];positions=[];receivers=[];train=[];test=[];records={}
    rng=np.random.default_rng(124821)
    offset=0
    for name in GROUPS:
        a,xyz=variance.combined(name)
        ix=np.flatnonzero(a[:,28]>LIMIT)
        for previous in ['averages','bandmean']:
            with np.load(W/previous/name/'averages.npz') as z:assert not np.intersect1d(z['index'],ix).size
        # Keep the original, allocate batches in multiples of 16, cap the
        # work per site at 128 batches. Light values are never capped.
        n=np.minimum(128,16*np.ceil(a[ix,28].astype(float)/LIMIT).astype(int))
        assert np.all((n>=32)&(n<=128))
        ids=offset+np.arange(len(ix),dtype='<i4')
        original.append(a[ix]);positions.append(xyz[ix]);receivers.append(ix.astype('<i4'))
        train.append(np.repeat(ids,n-1))
        test.append(np.repeat(rng.choice(ids,128,replace=False),64))
        records[name]=dict(start=offset,size=len(ix),extra=int(sum(n-1)),total=float(a[:,27].sum(dtype=float)),
                           record=sha(W/name/'result.json'),prior=[sha(W/d/name/'averages.npz') for d in ('averages','bandmean')])
        print(name,len(ix),int(sum(n-1)),flush=True)
        offset+=len(ix)
        del a,xyz
    fit,held=np.concatenate(train),np.concatenate(test)
    ids=np.r_[fit,held]
    order=rng.permutation(len(ids))
    old=np.vstack(original);xyz=np.vstack(positions);index=np.concatenate(receivers)
    assert len(old)==7354 and len(fit)==277526 and len(held)==32768 and SEED!=band['sensorSeed']
    budget=doc['storage']
    used=sum(p.stat().st_size for d in ('variance','additional','averages','bandmean','bonus001','band001')
             for p in (W/d).rglob('*') if p.is_file())
    pending=149*len(ids)+(12<<20)
    free=streams.g.room(4.21)
    assert used+pending<budget['supplement'] and free>budget['entryFloor']+pending+budget['package']+budget['review']
    FOLDER.mkdir()
    np.savez(FOLDER/'origins.npz',id=ids[order],train=order<len(fit),original=old,xyz=xyz,index=index)
    with contextlib.redirect_stdout(io.StringIO()):
        plan(FOLDER,xyz[ids[order]],evidence=records,extra=len(fit),held=len(held),threshold=LIMIT,
            origins=sha(FOLDER/'origins.npz'),sensorSeed=SEED,selector=sha(PLANNER),supplement=doc['source'],
            control=sha(variance.OUT/'assessment.json'),disk=dict(previous=used,pending=pending,free=free))
    print('Additional',len(fit),'controls',len(held),'pending',pending,sha(FOLDER/'plan.json'))

def verify():
    spec=read(FOLDER/'plan.json')
    assert spec['origins']==sha(FOLDER/'origins.npz') and spec['sites']==sha(FOLDER/'sites.npy')
    assert spec['selector']==sha(PLANNER) and spec['sensorSeed']==SEED and spec['supplement']==doc['source']
    assert spec['control']==sha(variance.OUT/'assessment.json') and spec['threshold']==LIMIT
    for name in GROUPS:
        rec=spec['evidence'][name]
        assert rec['record']==sha(W/name/'result.json')
        assert rec['prior']==[sha(W/f/name/'averages.npz') for f in ('averages','bandmean')]
    return spec

def evaluate():
    cfg=verify()
    data,pos=load(FOLDER.name)
    orig=np.load(FOLDER/'origins.npz')
    ids=orig['id'];fit=orig['train'];old=orig['original'].astype(float);xyz=orig['xyz']
    assert np.array_equal(xyz[ids],pos)
    count=1+np.bincount(ids[fit])
    assert np.array_equal(count,np.minimum(128,16*np.ceil(old[:,28]/LIMIT).astype(int)))
    check=np.bincount(ids[~fit],minlength=len(old))
    assert np.all((check==0)|(check==64)) and int(check.sum())==cfg['held']
    value=old.copy();ref=np.zeros((len(old),28))
    np.add.at(value,ids[fit],data[fit])
    np.add.at(ref,ids[~fit],data[~fit,:28])
    value/=count[:,None]
    ref/=64.
    noise=old[:,28]**2
    np.add.at(noise,ids[fit],data[fit,28].astype(float)**2)
    peak=old[:,29].copy()
    np.maximum.at(peak,ids[fit],data[fit,29])
    value[:,28]=np.sqrt(noise)/count
    value[:,29]=peak/count
    b=basis(unit(xyz[:,3:].astype(float)))
    for m in (old,value,ref):
        assert np.isfinite(m).all() and np.allclose(np.einsum('ij,ijk->ik',b,m[:,:27].reshape(-1,9,3))@Y,
                                                    m[:,27],rtol=.00002,atol=.000002)
    groups={}
    for name in GROUPS:
        r=cfg['evidence'][name]
        span=slice(r['start'],r['start']+r['size'])
        assert int((count[span]-1).sum())==r['extra']
        use=np.flatnonzero(check[span])+r['start']
        assert len(use)==128
        err=lambda m:abs(m[use,27]-ref[use,27])
        groups[name]=dict(count=r['size'],held=len(use),originalMAE=float(err(old).mean()),
               combinedMAE=float(err(value).mean()),maxError=float(err(value).max()),
               change=float((value[span,27]-old[span,27]).sum()/r['total']),
               newDispersion=np.percentile(value[span,28],[50,95,100]))
        print(name,groups[name],flush=True)
    RESULT.mkdir()
    np.savez(RESULT/'averages.npz',combined=value.astype('<f4'),held=ref[check>0],ids=np.flatnonzero(check))
    write(RESULT/'assessment.json',dict(plan=sha(FOLDER/'plan.json'),solver=sha(FOLDER/'result.json'),groups=groups,
        extra=cfg['extra'],held=cfg['held'],assessment=sha(RESULT/'averages.npz'),source=sha(PLANNER)))

def accepted():
    cfg=verify()
    rec=read(RESULT/'assessment.json')
    assert rec['plan']==sha(FOLDER/'plan.json') and rec['solver']==sha(FOLDER/'result.json')
    assert rec['source']==sha(PLANNER) and rec['assessment']==sha(RESULT/'averages.npz')
    assert all(rec['groups'][k]['combinedMAE']<rec['groups'][k]['originalMAE'] for k in GROUPS)
    return cfg

def combined(name):
    values,xyz=variance.combined(name)
    if name=='microplan':return values,xyz
    r=accepted()['evidence'][name]
    sl=slice(r['start'],r['start']+r['size'])
    with np.load(FOLDER/'origins.npz') as orig,np.load(RESULT/'averages.npz') as final:
        ids=orig['index'][sl]
        assert np.array_equal(ids,np.flatnonzero(values[:,28]>LIMIT))
        assert np.array_equal(values[ids],orig['original'][sl]) and np.array_equal(xyz[ids],orig['xyz'][sl])
        values[ids]=final['combined'][sl]
    return values,xyz

if __name__=='__main__':dict(schedule=schedule,evaluate=evaluate)[sys.argv[1]]()
