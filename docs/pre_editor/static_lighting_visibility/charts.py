"""Census the complete data on both sides. No scene-name, camera or material rules."""
from common import *
def directory(key):
    draws,w,atlas,(width,height,levels,n,charts,count)=gelm(key,True)
    k=3 if count==3 else 2
    nb=(n+15)//16
    b=w[:nb*k].reshape(-1,k)
    starts=b[:,-2]
    chartbase=int(b[-1,-1])+int(starts[-1]).bit_count()
    table=w[chartbase:chartbase+4*charts].reshape(-1,4)
    # Iterate blocks by lane to cap peak memory.
    ids=np.zeros((nb,32),'<u4')
    at=b[:,-1].copy()
    for i in range(32):
        at+=(starts>>i)&1
        ids[:,i]=np.where((b[:,0]>>i)&1,w[at-1],0)
    ids=ids.ravel()[:n*2].reshape(n,2)
    assert ((ids<=charts)|(ids>=2**31)).all()
    return ids,table,chartbase,atlas,(width,height,levels,n,charts,count)
def source(geo):
    p=L/geo
    meta=read(p/'meta.json')
    tri=np.memmap(p/'world.f32',dtype='<f4',mode='r').reshape(-1,3,3)
    assert tri.shape[0]==meta['total'] and sha(p/'world.f32')==meta['world']
    lookup=np.full(meta['mapped'],-1,'i')
    for row in meta['rows']:
        if row['gelm']<0:continue
        start,n=row['gelm'],row['count']
        lookup[start:start+n]=np.arange(n)+row['start']
    assert np.min(lookup)>=0
    return meta,tri,lookup
def survey(geo,tag):
    m,tri,lookup=source(geo)
    key=m['scene']
    ids,table,chartbase,atlas,(width,height,levels,n,nc,count)=directory(key)
    axis=table[:,0]&3
    tagid=table[:,0]
    rate=np.abs(table[:,1].view('f'))
    density=table[:,1].view('f')
    assert (axis<3).all()
    area=np.zeros(nc+1)
    lower=np.full((nc+1,3),np.inf)
    upper=np.full((nc+1,3),-np.inf)
    centre=np.zeros((nc+1,3))
    narrow=np.ones(nc+1)
    points=missing=0.
    for step in range(2):
        for i in range(0,len(ids),50000):
            which=np.arange(i,min(len(ids),i+50000))
            c=ids[which]
            elements=tri[lookup[which]].astype(float)
            u,v,w=elements.transpose(1,0,2)
            g=np.cross(v-u,w-u)
            a=np.linalg.norm(g,axis=1)*.5
            norm=unit(g)
            if step==0:
                points+=a[(c>=2**31).any(1)].sum()
                missing+=a[(c==0).all(1)].sum()
            for side in range(2):
                r=(c[:,side]>0)&(c[:,side]<2**31)&(a>1e-11)
                if not r.any():continue
                j=c[r,side]
                if step==0:
                    np.add.at(area,j,a[r])
                    np.minimum.at(lower,j,elements[r].min(1))
                    np.maximum.at(upper,j,elements[r].max(1))
                    np.add.at(centre,j,(g[r]*(1-2*side)))
                else:np.minimum.at(narrow,j,(unit(centre[j])*norm[r]).sum(1)*(1-2*side))
    lower=lower[1:];upper=upper[1:]
    span=(upper-lower)
    size=np.take_along_axis(span,np.array([[1,2],[0,2],[0,1]])[axis],1)
    area=area[1:];narrow=narrow[1:];centre=unit(centre[1:])
    fill=area*np.abs(centre[np.arange(nc),axis])/np.prod(size,axis=1).clip(1.e-20)
    out=output(tag)
    np.savez(out/'charts.npz',axis=axis,rate=rate,tag=tagid,density=density,lo=lower,hi=upper,span=size,normal=centre,area=area,spread=narrow,fill=fill)
    print(key,'tri',n,'#sides',np.count_nonzero(ids),'projection',nc,'outline',width,height,levels,chartbase)
    print('point area',round(points,1),'missing',round(missing,1),'rate',np.percentile(rate,[0,25,50,75,100]))
    def info(sel):
        c=size[sel]
        return [sel.sum(),round(float(area[sel].sum()),2),int(np.ceil(c*rate[sel,None]+1.021).prod(1).sum()),*[int(np.prod(np.ceil(c*d)+1,axis=1).sum()) for d in [4,8,12,16]]]
    rec={}
    for name,test in [('all',area>0),('flat',narrow>.99999),('cuts',(tagid&20)>0),('complex',narrow<=.99999),('small',area<.04),('large',area>=16),
                      ('medium',(area>=.04)&(area<16)),('narrow',size.min(1)<.1),('lowfill',fill<.1)]:
        rec[name]=info(test&(area>0))
        print(name,rec[name])
    write(out/'census.json',dict(name=key,triangles=n,assigned=np.count_nonzero(ids),charts=nc,points=points,missing=missing,
         size=[width,height,levels],base=chartbase,sets=rec))
if __name__=='__main__':
    for a in sys.argv[1:]:survey(a+'Geo',a+'Stats')
