"""A second, disjoint application of the existing majority-path sampling rule."""
from collect import *
import contextlib,io
SPEC=ROOT/'docs/pre_editor/static_lighting_visibility/SAMPLING.md'
PLANNER=Path(__file__)
FIRST=W/'additional/plan.json'
CONTROL=W/'averages/assessment.json'
BAND=W/'variance'
OUT=W/'bandmean'
SEED=716537

def header():
    primary=read(FIRST)
    proof=read(CONTROL)
    assert proof['plan']==sha(FIRST) and proof['solver']==sha(W/'additional/result.json')
    assert sha(W/'averages/holdout.npz')==proof['assessment']
    assert primary['rule']==sha(Path(concentrated.__file__))
    assert primary['micro']['selected']==0 and primary['micro']['maxPeak']<primary['micro']['q95']
    assert all(g['after']['mean']<g['before']['mean'] for g in proof['groups'])
    assert any(g['unselectedPeak']['mean']>1. for g in proof['groups'])
    assert SEED not in (31397,primary['sensorSeed'])
    return primary

def schedule():
    prior=header()
    assert not BAND.exists()
    rng=np.random.default_rng(362851)
    owners=[];prior_rows=[];positions=[]
    evidence=[]
    last=None
    for j,rec in enumerate(prior['evidence']):
        name=rec['original']
        if name!=last:
            if last:del data,xyz
            data,xyz=load(name)
            last=name
        assert rec['record']==sha(W/name/'result.json')
        start=rec['first']
        a=data[start:start+rec['n']]
        y,p=a[:,27],a[:,29]
        q,r=rec['q95'],rec['remainder']
        assert float(np.percentile(y[y>0],95))==q and (y.astype(float)-p).max()==r
        broad=(p>q)&(2.*p>y)
        first=broad&(p>r)
        assert np.array_equal(np.flatnonzero(first)+start,[i for k,i,t,_ in prior['owners'] if j==k and t=='high'])
        take=np.flatnonzero(broad&~first)
        steps=64*np.ceil(p[take].astype(float)/q).astype(int)
        assert np.all(steps>=128)
        count=int((steps-1).sum())
        evidence.append(dict(rec,selected=len(take),additional=count,earlier=int(first.sum()),
                             energy=float(y[take].sum(dtype=float)),pilot=int(broad.sum())))
        if not len(take):continue
        # Highest remaining and unbiased random controls are never averaged in.
        rest=np.flatnonzero(~broad)
        top=rest[np.argsort(-p[rest],kind='stable')[:32]]
        sample=rng.choice(np.setdiff1d(rest,top),32,replace=False)
        for label,idx in [('high',take),('control',top),('random',sample)]:
            for k,i in enumerate(idx):
                n=int(steps[k]-1) if label=='high' else 0
                owners.append([j,int(i+start),label,n])
                prior_rows.append(a[i].copy())
                positions.append(xyz[i+start].copy())
        print(rec['group'],len(take),count,flush=True)
    group=np.arange(len(owners),dtype='<i4')
    fit=np.repeat(group,[r[3] for r in owners])
    test=np.repeat(group,64)
    ids=np.r_[fit,test]
    train=np.arange(len(ids))<len(fit)
    order=rng.permutation(len(ids))
    sensors=np.asarray(positions,'<f4')
    assert len(fit)==194909 and len(test)==84160 and sum(x['selected'] for x in evidence)==1059
    # This study already reserved 144 MiB of supplemental writes.
    # Count persisted input, blocks, controls and additional temporary data.
    used=sum(p.stat().st_size for d in (W/'additional',W/'averages',W/'bonus001') for p in d.rglob('*') if p.is_file())
    pending=149*len(ids)+(48<<20)
    budget=doc['storage']
    free=streams.g.room(4.21)
    assert used+pending<budget['supplement'] and free>budget['entryFloor']+pending+budget['package']+budget['review']
    BAND.mkdir()
    np.savez(BAND/'origins.npz',id=ids[order],train=train[order],original=np.asarray(prior_rows,'<f4'),xyz=sensors)
    with contextlib.redirect_stdout(io.StringIO()):
        plan(BAND,sensors[ids[order]],evidence=evidence,owners=owners,extra=len(fit),held=len(test),
             origins=sha(BAND/'origins.npz'),rule=sha(Path(concentrated.__file__)),sensorSeed=SEED,
             selector=sha(PLANNER),spec=sha(SPEC),supplement=doc['source'],prior=sha(FIRST),control=sha(CONTROL),
             disk=dict(previous=used,pending=pending,free=free))
    print('Fit, reserved tests, pending bytes',len(fit),len(test),pending,sha(BAND/'plan.json'))

def verify():
    profile=read(BAND/'plan.json')
    assert profile['selector']==sha(PLANNER) and profile['prior']==sha(FIRST) and profile['control']==sha(CONTROL)
    assert profile['rule']==sha(Path(concentrated.__file__)) and profile['spec']==sha(SPEC)
    assert profile['origins']==sha(BAND/'origins.npz') and profile['sensorSeed']==SEED
    assert profile['supplement']==doc['source'] and profile['sites']==sha(BAND/'sites.npy')
    assert profile['count']==profile['extra']+profile['held']
    assert all(row['record']==sha(W/row['original']/'result.json') for row in profile['evidence'])
    return profile

def evaluate():
    verify()
    OUT.mkdir()
    def solved(label):
        if isinstance(label,str):return load(label)
        assert label.parent==OUT
        return merged(label.name,OUT.name)
    concentrated.solved=solved
    concentrated.evaluate(OUT,BAND.name,BAND.name)

def accepted():
    profile=verify()
    assessment=read(OUT/'assessment.json')
    assert assessment['plan']==sha(BAND/'plan.json') and assessment['solver']==sha(BAND/'result.json')
    assert assessment['assessment']==sha(OUT/'holdout.npz')
    assert assessment['held']==profile['held'] and assessment['extra']==profile['extra']
    assert all(g['after']['mean']<g['before']['mean'] for g in assessment['groups'])
    assert sum(g['selected'] for g in assessment['groups'])==1059
    return profile

def combined(name):
    # Both passes were evaluated against the same initial field. The
    # addresses are disjoint, and neither set of assessment rays is eligible.
    values,xyz=merged(name)
    if name=='microplan':return values,xyz
    target=OUT/name
    rec=read(target/'result.json')['supplement']
    assert rec['original']==name and rec['record']==sha(W/name/'result.json')
    assert rec['averages']==sha(target/'averages.npz') and rec['proof']==sha(OUT/'assessment.json')
    with np.load(target/'averages.npz') as z,np.load(W/'averages'/name/'averages.npz') as old:
        idx=z['index']
        assert not np.intersect1d(old['index'],idx).size and np.array_equal(values[idx],z['original'])
        assert len(idx)==len(np.unique(idx))==rec['count']
        values[idx]=z['combined']
    return values,xyz

if __name__=='__main__':dict(schedule=schedule,evaluate=evaluate)[sys.argv[1]]()
