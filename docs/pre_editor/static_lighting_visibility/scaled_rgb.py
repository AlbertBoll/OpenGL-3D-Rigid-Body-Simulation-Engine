"""Signed RGB SH9 with exact half DC, exact half block scale and three signed 10-bit channels per term."""
from common import *
from pack import basis
import math
def encode(row):
    assert row.dtype==np.uint32 and row.shape[1]==14
    h=row.view('<f2')
    assert np.isfinite(h).all() and not np.any(h[:,27])
    count=len(row)
    dst=np.zeros((count,10),'<u4')
    target=dst[:,:2].view('<f2')
    target[:,:3]=h[:,:3]
    d=h[:,3:27].reshape(-1,8,3).astype(float)
    scale=np.max(abs(d),axis=(1,2))
    target[:,3]=scale
    assert np.array_equal(target[:,3].astype(float),scale)
    ratio=np.divide(511.,scale,out=np.zeros_like(scale),where=scale>0.)
    q=np.rint(d*ratio[:,None,None]).astype('<i4')
    assert np.max(abs(q))<=511
    v=q.view('<u4')&1023
    dst[:,2:]=v[:,:,0]|(v[:,:,1]<<10)|(v[:,:,2]<<20)
    return dst
def decode(block):
    a=block[:,:2].view('<f2').astype(float)
    assert np.isfinite(a).all() and np.all(a[:,3]>=0.)
    w=block[:,2:]
    assert np.all((w>>30)==0)
    signed=np.stack([((w>>shift)&1023).astype('i') for shift in [0,10,20]],axis=2)
    signed[signed>511]-=1024
    assert np.min(signed)>=-511
    return np.concatenate([a[:,:3].reshape(-1,1,3),signed*(a[:,3]/511.)[:,None,None]],axis=1)
def compare(rows,directions,quant=None):
    # Each row is nonnegative at the normal before display. Clamp follows the SH evaluation.
    out=np.empty((len(rows),6),'f')
    for j in range(0,len(rows),8192):
        sl=slice(j,j+8192)
        block=encode(rows[sl])
        if quant is not None:assert np.array_equal(quant[sl],block)
        decoded=decode(block)
        original=rows[sl].view('e')[:,:27].reshape(-1,9,3).astype(float)
        delta=decoded-original
        bound=np.sqrt(np.sum(delta**2,axis=1)*8/(4.*np.pi))
        assert np.all(delta[:,0]==0.)
        n=basis(unit(directions[sl].astype(float)))
        radiance=lambda v:np.maximum(0,np.einsum('ij,ijk->ik',n,v))
        base=radiance(original)
        demod=radiance(decoded)
        err=abs(demod-base)
        assert (err<=bound+1.e-8).all()
        out[sl]=np.stack([base@Y,demod@Y,err.mean(1),bound.max(1),bound@Y,
                          np.max(abs(delta),axis=(1,2))],axis=1)
    a,b,err,worst,ym,step=out.T
    def desc(q):
        y=abs(b[q]-a[q])
        return dict(n=int(q.sum()),meanY=a[q].mean(),newY=b[q].mean(),mae=y.mean(),rgb=err[q].mean(),
            pY=np.percentile(y,[50,90,95,99,99.9,100]),maxBound=worst[q].max(),
            pBoundY=np.percentile(ym[q],[50,90,95,99,99.9,100]),dcExact=True,maxAbs=step[q].max(),
            previousZero=np.sum(a[q]==0.),newPositive=np.sum((b[q]>0.)&(a[q]==0.)))
    return dict(all=desc(a>=0.),shadow=desc(a<=.01))
def grid_normals(tag):
    rec=read(L/tag/'record.json')
    a=np.memmap(L/tag/'stream.bin','<u4','r')
    assert rec['layout']==2 and a[6]==14 and sha(L/tag/'stream.bin')==rec['sha']
    directions=np.empty((int(a[7]),3),'f')
    first=0
    for name in rec['plans']:
        f=L/name/'sites.npy'
        cfg=read(L/name/'plan.json')
        assert sha(f)==(cfg['siteFile'] if 'siteFile' in cfg else cfg['sites'])
        sites=np.load(f,mmap_mode='r')
        directions[first:first+len(sites)]=sites[:,3:]
        first+=len(sites)
    assert first==len(directions)
    return a,directions
def run(name,tag):
    t=time.monotonic()
    a,n=grid_normals(name)
    results=compare(a[a[10]:a[11]].reshape(-1,14),n)
    dst=output(tag)
    write(dst/'result.json',dict(grid=name,stream=sha(L/name/'stream.bin'),summary=results,elapsed=time.monotonic()-t,encoder=sha(D/'scaled_rgb.py')))
    for k,r in results.items():print(name,k,r['n'],r['mae'],r['rgb'],r['pY'],r['pBoundY'],flush=True)
if __name__=='__main__':run(*sys.argv[1:])
