"""Matched one-variable controls for emission, off-screen coverage and culling."""
from measure import *
from apertures import records

def readbacks(label):
    d=W/label
    assert read(d/'exit.json')['code']==0
    rig,_=records()
    projected=rig[26]
    points=np.unique(np.vstack(list(projected['geometry'].values())).reshape(-1,3),axis=0)
    clip=np.c_[points,np.ones(len(points))]@np.fromfile(d/'40.vp',sep=' ').reshape(4,4).T
    # A positive homogeneous plane distance on every vertex excludes
    # every triangle, including the handle. No screen-space hit is possible.
    assert (clip[:,1]>clip[:,3]).all() and clip[:,3].min()>0
    bound=(clip[:,1]/clip[:,3]).min()
    print('Offscreen',len(points),bound)
    proof=dict(driver=sha(Path(__file__)),start=sha(d/'start.json'),
               controls=sha(d/'controls.txt'),rig=sha(G1/'rig/fixtures.json'),
               offscreen=dict(number=27,vertices=len(points),minimumNDC=bound),readbacks={},aperture={})
    for i in [*range(6),*range(40,57)]:
        name=d/f'{i}.png'
        if not name.exists():Image.fromarray(array(d,i)).save(name)
        assert np.array_equal(normal(name),array(d,i))
        for p in [name,d/f'{i}.half',d/f'{i}.vp']:
            if p.exists():proof['readbacks'][p.name]=sha(p)
    for k,name in [(40,'offscreen'),(44,'floor'),(48,'grazing')]:
        assert len({sha(d/f'{i}.vp') for i in range(k,k+4)})==1
        result,dark,analytic,again=[linear(d,i) for i in range(k,k+4)]
        assert np.array_equal(array(d,k),array(d,k+3))
        stationary=abs(result-again)
        assert stationary.max()<.0001
        def stats(q):
            y=q@Y
            assert np.isfinite(y).all()
            return dict(minimum=y.min(),maximum=y.max(),pixelsAbove0p00001=int((y>.00001).sum()),
                        pixelsAbove0p001=int((y>.001).sum()),sum=y.sum(),mean=y.mean(),p99=np.percentile(y,99))
        # Neither difference is used in rendered lighting. These measure
        # isolated positive terms after multisample HDR resolve.
        pane=stats(result-dark)
        released=stats(analytic-dark)
        assert pane['minimum']>=-.0001 and pane['pixelsAbove0p001']>1000
        assert released['minimum']>=-.0001 and released['pixelsAbove0p001']>1000
        proof['aperture'][name]=dict(first=k,emitted=pane,displacedAnalytic=released,
                             stationaryPeak=stationary.max(),changedChannels=int(np.count_nonzero(stationary)))
        print(name,pane,released['sum'],stationary.max())
    # Same scene/camera without the proven patches, retaining near returns.
    assert sha(d/'48.vp')==sha(d/'52.vp')
    a,b=linear(d,48),linear(d,52)
    ext=(a-b)@Y
    record=read(W/'corridors.json')
    vp=np.fromfile(d/'48.vp',sep=' ').reshape(4,4)
    checks={}
    for i in (25,26):
        entry=record['proof'][str(i)]
        point=entry['cameras']['Grazing paving']['specular']
        c=vp@np.r_[point,1]
        x,y=(np.array([960,540])+c[:2]/c[3]*[960,-540]).astype(int)
        image=ext[y-68:y+68,x-88:x+88]
        checks[str(i+1)]=dict(x=int(x),y=int(y),above=int((image>.001).sum()),peak=image.max(),mean=image.mean())
        print('Beyond cutoff',i+1,checks[str(i+1)])
        assert checks[str(i+1)]['above']>100
    proof['extensions']=dict(image=stats(a-b),checks=checks)
    rows=list(csv.DictReader((d/'received.csv').open()))
    times={int(r['frame']):int(r['gpu_ns'])/1.e6 for r in csv.DictReader((d/'passes-1.csv').open())
           if r['pass']=='opaque' and r['gpu_ns']}
    proof['lightMask']=[]
    for i in range(53,57):
        j=next(j for j,r in enumerate(rows) if int(r['shot'])==i)
        block=rows[j-47:j]
        assert all(r['shot']=='-1' and r['action']==rows[j]['action'] for r in block)
        t=np.array([times[int(r['clock'])] for r in block])
        a,b=linear(d,0),linear(d,i)
        # Held 8-bit result is also compared without the extra masks.
        q=abs(a-b)
        rgb=abs(array(d,0).astype(float)-array(d,i))
        proof['lightMask'].append(dict(shot=i,slabs=rows[j]['action']=='view',count=len(t),
            mean=t.mean(),median=np.median(t),hdrMax=q.max(),changed=int(np.count_nonzero(q)),displayMax=rgb.max()))
        print(proof['lightMask'][-1])
    put(d/'isolation.json',proof)

if __name__=='__main__':readbacks(sys.argv[1])
