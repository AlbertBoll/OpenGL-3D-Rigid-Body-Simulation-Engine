"""Estimate conservative candidates on G2 registered samples. No renderer timing here."""
from regions import W, names, locate, np, put, sha
from apertures import records

def estimate(output,study):
    rig,_=records()
    lamp=np.array([[*r['position'],r['light']['range']] for r in rig],np.float32)
    origin=(lamp[:,:3]-lamp[:,3:]).min(0)
    scale=64/((lamp[:,:3]+lamp[:,3:]).max(0)-origin)
    eps=64*np.finfo('f').eps
    result=dict(survey={},positions=lamp,origin=origin,scale=scale,projection={})
    for i,n in enumerate(names):
        s,p,_,_,_=locate(n)
        file=W/study/f'{i}.vp'
        result['projection'][n]=sha(file)
        vp=np.fromfile(file,sep=' ').reshape(4,4)
        # One-pixel expansion, 16-pixel tiles, logarithmic camera depth.
        t0=(s//16)*16-1
        t1=np.minimum(t0+18,[1921,1081])
        a,b=[(2*t/[1920,1080]-1)*[1,-1] for t in [t0,t1]]
        depth=p@vp[3,:3]+vp[3,3]
        lo=np.maximum(depth,.0625).astype('f').view('u4')>>21
        di=(lo<<21).view('f')
        du=((lo+1)<<21).view('f')
        counts=np.zeros(3)
        cell=np.clip((p.astype('f')-origin)*scale,0,63).astype(int)
        missed=0
        for source in lamp:
            c=source[:3].astype(float)
            rad=float(source[3])
            end=vp@np.r_[c,1]
            tests=(end[3]+rad>=di)&(end[3]-rad<=du)
            for j in range(2):
                for h,q in [(1,a),(-1,b)]:
                    t=q[:,j]
                    reach=rad*np.linalg.norm(vp[j,:3]-t[:,None]*vp[3,:3],axis=1)
                    tests&=(h*(1-j*2)*(end[j]-end[3]*t)>=-reach)
            reach=rad+eps*(1+abs(c)+rad+abs(origin))
            lower=np.clip((c-origin-reach)*scale,0,63).astype(int)
            upper=np.clip((c-origin+reach)*scale,0,63).astype(int)
            passes=((cell>=lower)&(cell<=upper)).all(axis=1)
            inside=(np.sum((p.astype('f')-source[:3])**2,axis=1)<source[3]**2)
            missed+=np.count_nonzero(inside&~passes)
            counts+=np.array([tests.sum(),(tests&passes).sum(),inside.sum()])/len(p)
        assert not missed
        result['survey'][n]=dict(samples=len(p),tileDepth=counts[0],refinement=counts[1],
                                 withinRadius=counts[2],falseRejections=missed)
        print(n,counts.round(2))
    put(W/output,result)

if __name__=='__main__':estimate('ranges.json','study01')
