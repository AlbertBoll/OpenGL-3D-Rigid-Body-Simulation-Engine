"""Recheck the exact addresses, normal anchors, training/holdout split and weighted totals."""
from peaks import *
import collect,subprocess
SCRIPT=Path(__file__)
OUT=W/'tailscores'

def cpu_segments(name):
    assert name=='microextra'
    run,=[p for p in W.glob('grain[0-9]*') if (p/'done.json').is_file()]
    code="import peaks_run as p;p.cpu_done(p.W/p.sys.argv[1],p.read(p.G/'admitted.json'))"
    subprocess.run([sys.executable,'-B','-c',code,run.name],cwd=HERE,check=True)
    return run.name

def evaluate(key):
    spec=check(key)
    # The original start checker recognizes just one CPU plan name.
    # Use the explicit CPU checker for the new CPU-only supplemental block,
    # retaining the Day block verifier and the G2 statistical checks.
    prior=collect.starts
    try:
        if spec['cpu']:collect.starts=cpu_segments
        collect.gather(key)
        data,pos=collect.load(key)
    finally:collect.starts=prior
    groups=TARGETS[key][0]
    proof,fresh=candidates(groups)
    assert proof==spec['evidence']
    with np.load(W/key/'origins.npz') as src:
        assert all(np.array_equal(src[k],v) for k,v in fresh.items())
        ids=src['id'];fit=src['train'];old=src['original'].astype(float)
        xyz=src['xyz'];weight=src['weight'].astype(float)
    assert np.array_equal(xyz[ids],pos)
    assert np.all(np.bincount(ids[fit],minlength=len(old))==63)
    held=np.bincount(ids[~fit],minlength=len(old))
    assert np.all((held==0)|(held==64)) and int(held.sum())==spec['held']
    assert len(data)==spec['count'] and int(fit.sum())==spec['extra']
    total=weight+63
    value=old*weight[:,None]
    ref=np.zeros((len(old),28))
    np.add.at(value,ids[fit],data[fit])
    np.add.at(ref,ids[~fit],data[~fit,:28])
    value/=total[:,None]
    ref/=64.
    noise=(old[:,28]*weight)**2
    np.add.at(noise,ids[fit],data[fit,28].astype(float)**2)
    peak=old[:,29]*weight
    np.maximum.at(peak,ids[fit],data[fit,29])
    value[:,28]=np.sqrt(noise)/total
    value[:,29]=peak/total
    b=basis(unit(xyz[:,3:].astype(float)))
    for a in (old,value,ref):
        assert np.isfinite(a).all() and np.allclose(np.einsum('ij,ijk->ik',b,a[:,:27].reshape(-1,9,3))@Y,
                                                    a[:,27],rtol=.00002,atol=.000002)
    report={}
    for name,r in proof.items():
        span=slice(r['start'],r['start']+r['size'])
        use=np.flatnonzero(held[span])+r['start']
        assert len(use)==min(128,r['size'])
        err=lambda m:m[use,27]-ref[use,27]
        v=value[span]
        report[name]=dict(sites=r['size'],independent=len(use),
             initialMAE=float(abs(err(old)).mean()),finalMAE=float(abs(err(value)).mean()),
             initialBias=float(err(old).mean()),finalBias=float(err(value).mean()),
             maximum=float(abs(err(value)).max()),p95=float(np.percentile(abs(err(value)),95)),
             stillDominant=int(np.sum((v[:,29]>=.05)&(2*v[:,29]>v[:,27]))),
             totalChange=float((v[:,27]-old[span,27]).sum()/r['total']),
             dispersion=np.percentile(v[:,28],[50,95,100]))
        print(name,report[name],flush=True)
    out=OUT/key
    out.mkdir(parents=True)
    np.savez(out/'averages.npz',combined=value.astype('<f4'),held=ref[held>0],ids=np.flatnonzero(held))
    write(out/'assessment.json',dict(plan=sha(W/key/'plan.json'),solver=sha(W/key/'result.json'),groups=report,
        script=sha(SCRIPT),dispatch=sha(HERE/'peaks_run.py'),camera=sha(HERE/'microextra.py'),
        extra=spec['extra'],held=spec['held'],assessment=sha(out/'averages.npz')))

def accepted(key):
    spec=check(key)
    out=OUT/key
    v=read(out/'assessment.json')
    assert v['plan']==sha(W/key/'plan.json') and v['solver']==sha(W/key/'result.json')
    assert v['assessment']==sha(out/'averages.npz') and v['script']==sha(SCRIPT)
    assert v['dispatch']==sha(HERE/'peaks_run.py') and v['camera']==sha(HERE/'microextra.py')
    assert spec['extra']==v['extra'] and spec['held']==v['held']
    assert all(r['finalMAE']<r['initialMAE'] for r in v['groups'].values())
    return spec

def revised(name):
    a,xyz=load(name) if name=='microplan' else spread.combined(name)
    key='microextra' if name=='microplan' else 'priority'
    r=accepted(key)['evidence'][name]
    span=slice(r['start'],r['start']+r['size'])
    with np.load(W/key/'origins.npz') as src,np.load(OUT/key/'averages.npz') as final:
        ix=src['index'][span]
        assert np.array_equal(ix,np.flatnonzero((a[:,29]>=.05)&(2*a[:,29]>a[:,27])))
        assert np.array_equal(a[ix],src['original'][span]) and np.array_equal(xyz[ix],src['xyz'][span])
        a[ix]=final['combined'][span]
    return a,xyz

if __name__=='__main__':evaluate(sys.argv[1])
