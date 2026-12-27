"""Replay the full packed-field check with final pre-filter dispersion and two localized witnesses."""
from peaks_result import *
import check_signal,remaining
def variation(rec,p,a,m,row,visible):
    assert not (a[:,0]==1).any()
    proxy=np.zeros((len(a),2))
    for k,name in [(0,'baseflow'),(2,'cellplan'),(3,'planes'),(4,'coverflow')]:
        values,_=remaining.source(name)
        sigma=np.repeat(values[:,28,None],2,axis=1)
        del values
        last=read(W/'lastpass/plan.json')['groups'][name]
        sl=slice(last['start'],last['start']+last['size'])
        with np.load(W/'lastpass/origins.npz') as prev:
            sigma[prev['index'][sl],0]=prev['original'][sl,28]
        r=accepted('priority')['evidence'][name]
        sl=slice(r['start'],r['start']+r['size'])
        with np.load(W/'priority/origins.npz') as old:
            sigma[old['index'][sl],0]=old['original'][sl,28]
        if name in ('baseflow','coverflow'):
            small=np.column_stack([load('microplan')[0][:,28],revised('microplan')[0][:,28]])
            tight=np.load(W/name/'tight.npy')
            n=read(W/'microplan/plan.json')['base']
            mask=np.ones(len(sigma)+len(tight),bool)
            mask[tight]=False
            full=np.empty((len(mask),2),'<f4')
            full[mask]=sigma
            full[tight]=small[:n] if k==0 else small[n:]
            sigma=full
        use=a[:,0]==k
        weights=a[use,4:].view('<f4')
        for j in range(3 if k==3 else 1):
            proxy[use]+=sigma[a[use,1+j]]*weights[:,j,None]
    result={}
    old=read(W/'decode01/signal.json')['dispersion']
    for i,label in enumerate(rec['labels']):
        use=(p[:,0]==i)&visible
        r=dict(count=int(use.sum()))
        for j,key in enumerate(('before','after')):
            x=proxy[use,j]
            r[key]=dict(above=int(np.sum(x>spread.LIMIT)),mean=float(x.mean()),percentiles=np.percentile(x,[50,99,99.9,100]))
        assert r['before']['above']==old[label]['after']['above'] and abs(r['before']['mean']-old[label]['after']['mean'])<1.e-8
        result[label]=r
    return result

def witnesses(key):
    rec,report,p,lane,a,m,row,visible,opposite=check_signal.queries()
    cfg=read(T/'structure.json')
    grid,tree=cfg['grid'],cfg['tree']
    crop=read(W/'arcade01/crop.json')
    l,t,r,b=crop['bounds']
    ids=np.flatnonzero(visible&(p[:,0]==rec['labels'].index(crop['camera']))&
         (p[:,1]>=l)&(p[:,1]<r)&(p[:,2]>=t)&(p[:,2]<b))
    assert len(ids)==520 and np.all(a[ids,0]==3)
    weights=a[ids,4:].view('<f4')
    idx=a[ids,1:4]
    tri=words(G/'world.f32',9,'<f4').reshape(-1,3,3)[lane[ids]//2].astype(float)
    normal=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))*np.where(lane[ids,None]&1,-1.,1.)
    proof={}
    origin=np.load(W/'priority/origins.npz')
    sel=accepted('priority')['evidence']['cellplan']
    start=sel['start']
    pick,=np.flatnonzero(origin['index'][start:start+sel['size']]==251847)+start
    point=origin['xyz'][pick]
    assert np.allclose(point[:3],[-.581318,4.847737,4.632179])
    mask=(lane==339136)&(a[:,0]==2)&(a[:,1]==251847)
    assert mask.any()
    before=None
    for pack in ['package01','package02']:
        info=read(W/pack/'package.json')
        path=W/pack/HIGH
        pin(path,info['gehf'])
        panels=np.memmap(path,'<u4','r',offset=56+4*grid[10],shape=(grid[7],6))
        sh=decode(panels[idx].reshape(-1,6)).reshape(-1,3,9,3)
        taps=panels[idx[weights>0]]
        signals=np.einsum('ij,ijkl->ikl',weights,sh)
        avg=float((np.maximum(0.,np.einsum('ij,ijk->ik',basis(normal),signals))@Y).mean())
        cells=np.memmap(path,'<u4','r',offset=56+4*grid[2]+4*tree[10],shape=(tree[15],6))
        fn=unit(point[None,3:].astype(float))
        raw=origin['original'][pick] if before is None else np.load(OUT/'priority/averages.npz')['combined'][pick]
        def value(i):return float((np.maximum(0.,np.einsum('ij,ijk->ik',basis(fn),decode(cells[[i]])))@Y)[0])
        proof[pack]=dict(record=sha(W/pack/'package.json'),silk=avg,changed=int((taps!=before).any(1).sum()) if before is not None else 0,
                 plaster=raw[27:],stored=value(251847),samples=int(mask.sum()),point=point,adjacent=[value(251846),value(251848)])
        before=taps
    assert abs(proof['package01']['silk']-read(W/'arcade01/packed.json')['fieldY'])<1.e-8
    print(proof,flush=True)
    write(W/key/'local.json',dict(program=sha(Path(__file__)),decode=sha(W/key/'signal.json'),
          source=sha(W/'arcade01/measurement.json'),measurements=proof))
if __name__=='__main__':
    key=sys.argv[1]
    check_signal.dispersion=variation
    check_signal.resolve('package02',key)
    witnesses(key)
