"""Compose the affected contact answers and certified tail estimates.

Sites, receiver directions, cuts, topology, raw inputs and first solution remain
immutable. A near-clip correction takes precedence at its corresponding address.
"""
from field import *
from pathlib import Path
HERE=Path(__file__).resolve().parent
LABELS=['planehf','cellhf','basehf']

def merge(out,contact,label):
    stats=read(W/label/'result.json')
    desc=read(W/contact/'plan.json')
    assert stats['job']==contact and desc['contact'] and desc['driver']==sha(HERE/'near.py')
    assert desc['source']==sha(geo/'admitted.json') and desc['solver']==sha(HERE/'solve.py')
    assert desc['geometryTool']==sha(W/'nearbuild/inspect.exe')
    proof=dict(plan=sha(W/contact/'plan.json'),record=sha(W/label/'result.json'),ranges=[],near={})
    for name in stats['segments'].split('+'):
        run=W/name
        near=read(run/'near.json')
        assert near['script']==desc['driver'] and near['plan']==proof['plan']
        assert near['start']==sha(run/'start.json') and near['end']==sha(run/'done.json')
        assert near['effective']<=1.0001e-6 and abs(near['before']-.0001)<1.e-10
        proof['near'][name]=near
    data,pos=solved(label)
    take=0
    totals=[]
    for k,(r,src) in enumerate(zip(desc['indexes'],LABELS,strict=True)):
        path=W/desc['scan']/r['table']
        assert sha(path)==r['hash']
        ids=np.fromfile(path,'<u4').reshape(-1,2)[:,0]
        assert len(ids)==r['count']
        base=read(W/src/'result.json')
        assert r['name']==base['job']
        raw,points=solved(src)
        tail=W/'tail01'/src
        record=read(tail/'result.json')['supplement']
        assert record['original']==src and record['record']==sha(W/src/'result.json')
        assert record['averages']==sha(tail/'averages.npz')
        with np.load(tail/'averages.npz') as y:
            old=y['index']
            assert np.array_equal(y['original'],raw[old])
            values=y['combined']
        seg=slice(take,take+len(ids))
        assert np.array_equal(pos[seg],points[ids])
        target=out/src
        target.mkdir()
        pick=np.concatenate([old,ids])
        assert len(pick)==len(np.unique(pick))
        order=np.argsort(pick)
        combined=np.concatenate([values,data[seg]])[order]
        ix=pick[order]
        assert np.isfinite(combined).all()
        np.savez(target/'averages.npz',index=ix,original=raw[ix],combined=combined)
        q=raw[ids,27].astype(float)
        now=data[seg,27].astype(float)
        delta=abs(now-q)
        signal=raw[:,27].copy()
        signal[ix]=combined[:,27]
        peak=raw[:,29].copy()
        peak[ix]=combined[:,29]
        control=[]
        extent=[0,read(W/'ptuned/encode.json')['p']['samples'],len(signal)] if k==0 else [0,len(signal)]
        for start,end in zip(extent,extent[1:]):
            part=signal[start:end]
            high=peak[start:end]
            threshold=float(np.percentile(part[part>0.],95))
            residual=float((part.astype(float)-high).max())
            rare=np.flatnonzero((high>threshold)&(2.*high>part)&(high>residual))
            control.append(dict(start=start,end=end,q95=threshold,remainder=residual,
                dominant=(rare+start).tolist()))
        item=dict(original=src,small=len(ids),tail=len(old),amended=len(pick),
                  oldMean=q.mean(),newMean=now.mean(),meanDifference=delta.mean(),
                  changedOver005=int((delta>.05).sum()),maxDifference=delta.max(),check=control,
                  input=sha(W/src/'result.json'),output=sha(target/'averages.npz'))
        proof['ranges'].append(item)
        print(item,flush=True)
        take+=len(ids)
        totals.append((src,base,item))
    assert take==len(data)==desc['count']
    write(out/'assessment.json',proof)
    for src,base,item in totals:
        record={key:base[key] for key in ('solved','job','count','sites')}
        record.update(supplement=dict(original=src,record=item['input'],count=item['amended'],
                      averages=item['output'],proof=sha(out/'assessment.json')))
        write(out/src/'result.json',record)

if __name__=='__main__':merge(Path(sys.argv[1]),*sys.argv[2:])
