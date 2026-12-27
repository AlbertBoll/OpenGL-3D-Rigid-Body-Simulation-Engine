"""Apply the existing narrow Day extra-ray rule to independent receiver solves.

Keep all paths at equal weight, including the original batch. The holdout
and two control groups only measure the effect and never enter the bake.
"""
from field import *
from common import Y, unit
from pack import basis

def groups(label):
    doc=read(W/label/'result.json')
    assert doc['job'] in ('planes','cellplan','baseplan') and 'supplement' not in doc
    n=doc['count']
    if doc['job']=='planes':
        used=np.fromfile(W/'pvolume/used.bin','u1')
        k=int(np.count_nonzero(used))
        assert k==read(W/'pcoded/encode.json')['p']['samples']
        return [(0,k,'panels'),(k,n,'facets')]
    return [(0,n,doc['job'])]

def schedule(out,*labels):
    rng=np.random.default_rng(88176)
    report=[];owners=[];sensors=[];prior=[];additional=[];evaluation=[]
    for label in labels:
        data,xyz=solved(label)
        for start,end,name in groups(label):
            raw=data[start:end]
            y,noise,peak=raw[:,27:].T.copy()
            threshold=float(np.percentile(y[y>0.],95))
            remainder=float((y.astype(float)-peak).max())
            mask=(peak>threshold)&(2.*peak>y)&(peak>remainder)
            found=np.flatnonzero(mask)
            steps=(64*np.ceil(peak[found].astype(float)/threshold)).astype(int)
            assert np.all(steps>=128)
            rec=dict(original=label,record=sha(W/label/'result.json'),group=name,first=start,n=len(y),
                totalY=float(np.sum(y,dtype=float)),maxPath=float(peak.max()),q95=threshold,remainder=remainder,
                selected=len(found),additional=int((steps-1).sum()))
            print(rec,flush=True)
            report.append(rec)
            if not len(found):continue
            top=np.argsort(-np.where(mask,-1.,peak),kind='stable')[:32]
            rest=np.setdiff1d(np.flatnonzero(~mask),top)
            for cat,indices in [('high',found),('control',top),('random',rng.choice(rest,32,replace=False))]:
                for k,i in enumerate(indices):
                    at=len(owners)
                    n=int(steps[k]-1) if cat=='high' else 0
                    owners.append([len(report)-1,int(start+i),cat,n])
                    sensors.append(xyz[start+i].copy())
                    prior.append(raw[i].copy())
                    additional.extend([at]*n)
                    evaluation.extend([at]*64)
    ids=np.asarray(additional+evaluation,'<i4')
    train=np.arange(len(ids))<len(additional)
    order=rng.permutation(len(ids))
    sensors=np.asarray(sensors,'<f4').reshape(-1,6)
    np.savez(out/'origins.npz',id=ids[order],train=train[order],original=np.asarray(prior,'<f4').reshape(-1,30),xyz=sensors)
    plan(out,sensors[ids[order]],evidence=report,owners=owners,extra=len(additional),held=len(evaluation),
        origins=sha(out/'origins.npz'),rule=sha(Path(__file__)),sensorSeed=470923)

def evaluate(out,label,probe):
    src=W/label
    doc=read(src/'plan.json')
    assert doc['rule']==sha(Path(__file__)) and sha(src/'origins.npz')==doc['origins']
    assert read(W/probe/'result.json')['job']==label
    source=np.load(src/'origins.npz')
    ids=source['id'];fit=source['train'];before=source['original'].astype(float)
    rows,index,names,counts=zip(*doc['owners'])
    rows,index,names,counts=map(np.asarray,(rows,index,names,counts))
    data,pos=solved(probe)
    assert np.array_equal(source['xyz'][ids],pos)
    assert np.array_equal(np.bincount(ids[fit],minlength=len(counts)),counts)
    assert np.all(np.bincount(ids[~fit])==64) and np.array_equal(counts>0,names=='high')
    merged=before.copy()
    held=np.zeros_like(merged)
    np.add.at(merged,ids[fit],data[fit].astype(float))
    np.add.at(held,ids[~fit],data[~fit].astype(float))
    noise=before[:,28]**2
    peak=before[:,29].copy()
    np.add.at(noise,ids[fit],data[fit,28].astype(float)**2)
    np.maximum.at(peak,ids[fit],data[fit,29])
    merged/=(counts+1)[:,None]
    merged[:,28]=np.sqrt(noise)/(counts+1)
    merged[:,29]=peak/(counts+1)
    held/=64
    b=basis(unit(source['xyz'][:,3:].astype(float)))
    for estimate in [before,merged,held]:
        direct=np.einsum('ij,ijk->ik',b,estimate[:,:27].reshape(-1,9,3))@Y
        assert np.allclose(direct,estimate[:,27],rtol=.00002,atol=.000002)
    proof=dict(plan=sha(src/'plan.json'),solver=sha(W/probe/'result.json'),groups=[],extra=doc['extra'],held=doc['held'])
    high=counts>0
    labels=[]
    for j,rec in enumerate(doc['evidence']):
        base=rec['original']
        assert sha(W/base/'result.json')==rec['record']
        labels.append(base)
        mask=(rows==j)&high
        if not mask.any():continue
        def error(value,mask):
            d=np.abs(value[mask,27]-held[mask,27])
            return dict(mean=float(d.mean()),maximum=float(d.max()),count=len(d))
        fraction=float((merged[mask,27]-before[mask,27]).sum()/rec['totalY'])
        summary=dict(name=rec['group'],selected=int(mask.sum()),before=error(before,mask),after=error(merged,mask),
            unselectedPeak=error(before,(rows==j)&(names=='control')),random=error(before,(rows==j)&(names=='random')),
            fractionalChange=fraction)
        proof['groups'].append(summary)
        print(summary,flush=True)
    np.savez(out/'holdout.npz',index=index,initial=before,combined=merged,assessed=held)
    proof['assessment']=sha(out/'holdout.npz')
    write(out/'assessment.json',proof)
    for name in sorted(set(labels)):
        target=out/name
        target.mkdir()
        use=(np.array(labels)[rows]==name)&high
        np.savez(target/'averages.npz',index=index[use],original=before[use].astype('<f4'),combined=merged[use].astype('<f4'))
        original=read(W/name/'result.json')
        record={key:original[key] for key in ('solved','job','count','sites')}
        record.update(supplement=dict(original=name,record=sha(W/name/'result.json'),count=int(use.sum()),
            averages=sha(target/'averages.npz'),proof=sha(out/'assessment.json')))
        write(target/'result.json',record)
        view,_=solved(target)
        assert np.array_equal(view[index[use]],merged[use].astype('<f4'))
        print(name,int(use.sum()),flush=True)

if __name__=='__main__':
    dict(schedule=schedule,evaluate=evaluate)[sys.argv[2]](Path(sys.argv[1]),*sys.argv[3:])
