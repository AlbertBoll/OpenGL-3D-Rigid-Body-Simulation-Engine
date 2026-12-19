"""Inspect spatial sampling demand in the near-field proxy and at independent test locations."""
from geometry import *
from collections import Counter
def lookup(key):
    p=lab/key
    a=np.memmap(p/'support.bin','<u4','r').reshape(-1,8)
    g=np.memmap(p/'patches.bin','<f4','r').reshape(-1,12)
    guide=np.memmap(lab/'guide/guides.bin','<f4','r').reshape(-1,10)
    return a,g,guide
def bins(probe,sample,g,a):
    pts=np.fromfile(lab/probe/'points.u32','<u4').reshape(-1,128,128,5)
    result=[]
    for i,desc in enumerate(sample):
        r=pts[i,64,64]
        side=r[3]
        patch=np.flatnonzero(a[:,2]==side)
        if not len(patch):continue
        b=g[a[patch[0],0]]
        d=r[:3].view('f')-b[:3]
        M=b[3:9].reshape(2,3)
        uv=(M/np.linalg.norm(M,axis=1,keepdims=True))@d/.064
        xy=a[patch,3]
        dist=np.linalg.norm(np.c_[xy&65535,xy>>16]+.5-uv,axis=1)
        selected=patch[np.argsort(dist)[:8]]
        result.append((desc,uv,selected))
    return result
def run(key):
    a,g,G=lookup(key)
    values=a[:,4:].view('f')
    c,d,m,p=values.T
    guide=G[a[:,2]]
    z=guide[:,3]
    vertical=guide[:,1]
    stats=c*np.sqrt(np.clip(z*1.e3,0.,3.))/(1+25*d)
    print('inputs',len(a),'area',len(a)*.064**2)
    material=guide[:,8].copy().view('u4')
    for f in [.2,.3,.4,.5,.6,.8,1.]:
        v=stats>f
        counts=Counter(material[v])
        print(f,int(v.sum()),[(names[j][:15],k) for j,k in counts.most_common(6)])
    for label,uv,sel in bins('groundTruth',read(lab/'samples/points.json'),g,a):
        print(label,uv.round(2),'c,d,m,p,q,score')
        print(np.round(np.c_[values[sel],1000*z[sel],stats[sel]][:5],3))
if __name__=='__main__':run(sys.argv[1])
