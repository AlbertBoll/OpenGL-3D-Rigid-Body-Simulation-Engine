"""Relocate buried triangle fallbacks across an intersecting one-sided face.

The triangle, side, normal, field topology and all fine support are unchanged.
Keep the previous placements and solutions for inspection and recovery.
"""
from field import *

HERE=Path(__file__).resolve().parent
SOURCE='tightmerge/basehf'

def prepare(out,scan,tool):
    source=closure()
    folder=W/scan
    prior=W/SOURCE
    assert read(folder/'cost.json')['code']==0
    assert read(W/'full06/exit.json')['boardMinimum']>=1260
    layout=read(W/'tightshape/structure.json')
    assert layout['source']==sha(geo/'admitted.json')
    assert layout['forecastFree']>max(1260<<20,source['reserve'])
    job=read(folder/'job.json')
    desc=read(W/tool/'native.json')
    assert desc['exe']['outer']==job['exe']==sha(W/tool/'outer.exe')
    assert all(sha(ROOT/file)==pin for file,pin in desc['pins'].items())
    secondary=W/layout['secondary']
    base=read(W/'baseplan/plan.json')
    assert job['cmd'][1:]==[str(geo/'world.f32'),str(secondary),str(base['count'])]
    assert base['original']==sha(secondary/'samples.bin')
    assert layout['direct']==sha(secondary/'direct.bin')
    pairs=np.memmap(secondary/'direct.bin','<u4','r').reshape(-1,2)
    seq=pairs[pairs[:,1]>=2**31]
    assert np.array_equal(seq[:,1]-np.uint32(2**31),np.arange(base['count']))
    flags=np.fromfile(folder/'solid.bin','u1')
    assert len(flags)==N
    for item in meta['rows']:
        a=item['start']
        assert (flags[a:a+item['count']]==int(item['opaque'] and not item['two'])).all()
    table=folder/'outside.bin'
    rows=np.fromfile(table,'<u4').reshape(-1,9)
    ids=rows[:,0]
    taps=rows[:,3:].view('<f4').copy()
    assert (np.diff(ids.astype('i8'))>0).all() and (flags[rows[:,2]]==1).all()
    assert np.array_equal(seq[ids,0],rows[:,1])
    assert sha(W/'baseplan/sites.npy')==base['sites']==read(prior/'result.json')['sites']
    points=np.load(W/'baseplan/sites.npy',mmap_mode='r')[ids]
    assert np.array_equal(points[:,3:],taps[:,3:]) and np.any(taps!=points,axis=1).all()
    plan(out,taps,contact=True,source=sha(geo/'admitted.json'),scan=scan,
         index=sha(table),solid=sha(folder/'solid.bin'),driver=sha(HERE/'near.py'),
         solver=sha(HERE/'solve.py'),geometryTool=job['exe'],prior=sha(prior/'result.json'))

def merge(out,contact,label):
    stats=read(W/label/'result.json')
    desc=read(W/contact/'plan.json')
    assert stats['job']==contact and desc['contact'] and desc['driver']==sha(HERE/'near.py')
    assert desc['source']==sha(geo/'admitted.json') and desc['solver']==sha(HERE/'solve.py')
    assert desc['prior']==sha(W/SOURCE/'result.json')
    folder=W/desc['scan']
    assert desc['geometryTool']==read(folder/'job.json')['exe']
    assert desc['solid']==sha(folder/'solid.bin') and desc['index']==sha(folder/'outside.bin')
    rows=np.fromfile(folder/'outside.bin','<u4').reshape(-1,9)
    ids=rows[:,0]
    proof=dict(plan=sha(W/contact/'plan.json'),record=sha(W/label/'result.json'),near={})
    for name in stats['segments'].split('+'):
        run=W/name
        cam=read(run/'near.json')
        assert cam['script']==desc['driver'] and cam['plan']==proof['plan']
        assert cam['start']==sha(run/'start.json') and cam['end']==sha(run/'done.json')
        assert 0.<cam['effective']<=1.0001e-6 and abs(cam['before']-.0001)<1.e-10
        proof['near'][name]=cam
    data,taps=solved(label)
    assert np.array_equal(rows[:,3:].view('<f4'),taps)
    old,base=solved(SOURCE)
    raw,_=solved('basehf')
    assert np.array_equal(base[ids,3:],taps[:,3:])
    with np.load(W/SOURCE/'averages.npz') as f:
        pick=np.union1d(f['index'],ids)
        proof.update(preceding=len(f['index']),overlap=len(ids)+len(f['index'])-len(pick))
    before=old[ids,27].astype(float)
    old[ids]=data
    diff=old[ids,27]-before
    y=old[:,27]
    peak=old[:,29]
    threshold=float(np.percentile(y[y>0.],95))
    residual=float((y.astype(float)-peak).max())
    rare=np.flatnonzero((peak>threshold)&(2.*peak>y)&(peak>residual))
    proof.update(relocated=len(ids),q95=threshold,remainder=residual,dominant=rare.tolist(),
                 oldMean=before.mean(),newMean=y[ids].astype(float).mean(),
                 meanChange=np.abs(diff).mean(),changedOver005=int((np.abs(diff)>.05).sum()),
                 maxDifference=np.abs(diff).max())
    write(out/'assessment.json',proof)
    print(proof,flush=True)
    assert not len(rare)
    np.savez(out/'averages.npz',index=pick,original=raw[pick],combined=old[pick],
             moved=ids,placement=taps)
    oldRecord=read(W/'basehf/result.json')
    record={k:oldRecord[k] for k in ('job','count','solved','sites')}
    record.update(supplement=dict(original='basehf',record=sha(W/'basehf/result.json'),
                  count=len(pick),averages=sha(out/'averages.npz'),relocated=len(ids),
                  proof=sha(out/'assessment.json'),placement=desc['sites'],contact=contact))
    write(out/'result.json',record)
    result,positions=solved(out.name)
    assert np.array_equal(result,old) and np.array_equal(positions[ids],taps)

if __name__=='__main__':
    dict(prepare=prepare,merge=merge)[sys.argv[2]](Path(sys.argv[1]),*sys.argv[3:])
