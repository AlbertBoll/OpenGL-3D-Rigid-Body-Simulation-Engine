"""Compare both directions of normal-luminance zero crossings using actual final on-disk coefficients."""
from peaks_result import *
import remaining
def original(name):
    x,p=remaining.source(name)
    if name not in ('baseflow','coverflow'):return x,p
    micro,fine=remaining.source('microplan')
    subset=read(W/'microplan/plan.json')['base']
    seg=slice(0,subset) if name=='baseflow' else slice(subset,None)
    path=W/name/'tight.npy'
    pin(path,read(W/name/'plan.json')['selection'])
    tight=np.load(path)
    sites=np.load(W/'baseplan/sites.npy',mmap_mode='r') if name=='baseflow' else words(W/'cover05/sites.bin',6,'<f4')
    mask=np.ones(len(sites),bool)
    mask[tight]=False
    assert np.array_equal(sites[tight],fine[seg]) and np.array_equal(sites[mask],p)
    out=np.empty((len(mask),30),'<f4')
    out[tight]=micro[seg];out[mask]=x
    return out,sites

def check_all():
    package=W/'package02'
    record=read(package/'package.json')
    proof=read(T/'structure.json')
    assert streams.g.room(4.21)>40<<30 and record['config']==sha(T/'structure.json')
    for n,h in [(BASE,'gelm'),(HIGH,'gehf')]:
        pin(package/n,record[h])
        assert (package/n).samefile(SHOW/'Assets/Directional Lightmaps'/n)
    grid,tree=proof['grid'],proof['tree']
    scope={}
    for name,offset,count in [('base',0,proof['lanes']),('planes',56+4*grid[10],grid[7]),
          ('cellplan',56+4*grid[2]+4*tree[10],tree[15]),
          ('coverflow',56+4*grid[2]+4*tree[10]+24*tree[15],tree[5]-tree[15])]:
        rows=extra=missing=small=black=0
        loss=error=0.
        if name=='base':
            seq=words(W/'secondary2/direct.bin',2)[:,1]
            cell,loc=original('cellplan')
            own,fine=original('baseflow')
            packed=np.memmap(package/BASE,'<u4','r',offset=proof['descriptor']+4*proof['offset'],shape=(3,4096*1636,2))
            assert hashlib.sha256(packed).hexdigest()==record['encoding'][name]['texture']
        else:
            data,xyz=original(name)
            if name=='planes':data,_=stencil.filtered(data)
            packed=np.memmap(package/HIGH,'<u4','r',offset=offset,shape=(count,6))
            assert hashlib.sha256(packed).hexdigest()==record['encoding'][name]['sha']
        for first in range(0,count,32768):
            sl=slice(first,min(first+32768,count))
            if name=='base':
                ids=seq[sl]
                ref=np.empty((len(ids),27))
                n=np.empty((len(ids),3))
                for mask,values,sites in ((ids<2**31,cell,loc),(ids>=2**31,own,fine)):
                    idx=ids[mask]&np.uint32(0x7fffffff)
                    ref[mask]=values[idx,:27];n[mask]=sites[idx,3:]
                sh=compact_decode(np.ascontiguousarray(packed[:,sl,:].transpose(1,0,2)).reshape(-1,6))
            else:
                ref=data[sl,:27].astype(float)
                n=xyz[sl,3:].astype(float)
                sh=decode(packed[sl])
            b=basis(unit(n))
            a,y=[np.maximum(0.,np.einsum('ij,ijk->ik',b,s.reshape(-1,9,3)))@Y for s in (ref,sh)]
            rows+=len(a)
            black+=int((a==0).sum())
            extra+=int(((a==0)&(y>1.e-5)).sum())
            small+=int(((a>0)&(y==0)).sum())
            missing+=int(((a>1.e-5)&(y==0)).sum())
            error+=float(abs(y-a).sum())
            loss=max(loss,float(a[y==0].max(initial=0.)))
        known=record['encoding'][name]['error']
        assert rows==count==known['n'] and known['visibleZeros']==extra
        assert abs(known['normalMAE']-error/count)<1.e-12
        scope[name]=dict(rows=rows,exactlyBlack=black,blackLitAboveThreshold=extra,
                   allPositiveToBlack=small,aboveThresholdToBlack=missing,maximumLost=loss,mae=error/count)
        print(name,scope[name],flush=True)
        if name=='base':del cell,own,loc,fine,values,sites
        else:del data,xyz
    put(W/'decode02/zeros.json',dict(source=sha(Path(__file__)),package=sha(package/'package.json'),threshold=1.e-5,results=scope))
if __name__=='__main__':check_all()
