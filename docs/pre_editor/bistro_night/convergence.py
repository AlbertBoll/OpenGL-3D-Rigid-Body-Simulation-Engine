"""Compare true incident RGB at the same surface points. Treat the denser probe as another finite estimate."""
from paths import *
import numpy as np
def error(a,b):
    assert np.isfinite(a).all() and np.isfinite(b).all() and b.sum()>0 and a.min()>=0 and b.min()>=0
    y=np.array([.2126,.7152,.0722])
    log=lambda x:np.log2(1+(x@y)*4096)
    diff=log(a)-log(b)
    return dict(normalized=np.abs(a-b).sum()/b.sum(),bias=(a-b).sum()/b.sum(),
                logMAE=np.mean(np.abs(diff)),logRMS=np.sqrt(np.mean(diff**2)),p90=np.percentile(np.abs(diff),90))
def run(tag,study):
    out=scratch(tag)
    folder=lab/study
    meta=read(folder/'command.json')
    assert all(sha(lab/f)==h for f,h in meta['inputs'].items())
    assert sha(meta['cmd'][0])==meta['exe']
    maps=np.fromfile(folder/'sampled.bin','<u4')&0x7fffffff
    tri=read(lab/'mesh/mesh.json')['count']
    emit=np.memmap(lab/'inputs/objects.bin','<u4','r',offset=12+4*tri,shape=tri)
    regular=emit[maps]==0xffffffff
    result={}
    for kind,trials,best in [('direct',[1,6,12,24,36,48,72],192),('incoming',[64,128,256,384,512,768,1024,1536,2048],8192)]:
        def samples(n):
            f=folder/(kind+str(n)+'.bin')
            data=np.fromfile(f,'<f').reshape(len(maps),-1)
            return data[:,:3].astype(float),data[:,3:].view('u4')
        b,_=samples(best)
        result[kind]={}
        for n in trials:
            a,cols=samples(n)
            row=dict(all=error(a,b),nonluminous=error(a[regular],b[regular]))
            if kind=='direct':
                rays,q,d=cols.mean(0)
                row.update(rays=rays,hits=q,corrections=d)
            result[kind][1.75 if n==1 else n]=row
            print(kind,n,*np.round([row['nonluminous'][x] for x in ('normalized','bias','logMAE','logRMS')],5),*np.round(cols.mean(0),2))
    pins={p.name:sha(p) for p in folder.iterdir() if p.is_file()}
    write(out/'report.json',dict(n=len(maps),nonluminous=int(regular.sum()),keys=result,pins=pins))
if __name__=='__main__':run(*sys.argv[1:])
