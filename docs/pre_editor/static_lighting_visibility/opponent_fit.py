"""Rate-distortion experiment at fixed size. No change to the decoder or DC.
Choose representable AC terms to penalize error over the full sphere plus
extra error at the geometric normal. Camera, material and image independent.
"""
from opponent import *
from math import sin,cos,pi
def select(x,unit,b,levels,rate,offset,emphasis):
    # Optional two-channel chroma group shares its exponent.
    n=len(x)
    chan=x.shape[2]
    high=np.max(abs(x),axis=(1,2))/unit
    first=np.ceil(rate*np.log2(np.maximum(high,2.**(-offset/rate)))).astype(int)+offset
    assert first.min()>=0 and first.max()<=255
    best=np.full(n,np.inf)
    codes=np.zeros(x.shape,'<i4')
    exps=np.zeros(n,'<u4')
    # Mean squared error on the sphere = sum of squared SH errors / 4pi.
    # Emphasis 1 gives it the same weight as normal-incidence error.
    v=b[:,:,None]
    w=emphasis*4*pi
    norm=1.+w*v*v
    rows=np.arange(n)[:,None]
    ch=np.arange(chan)[None,:]
    for k in range(4):
        code=np.minimum(first+k,255)
        step=(unit*np.exp2((code-offset)/rate)/levels)
        ideal=x/step[:,None,None]
        q=np.rint(ideal)
        assert np.max(abs(q))<=levels
        err=q-ideal
        d=np.sum(err*v,axis=1)
        # Up to two improving unit changes per channel. A change of s=+/-1
        # in coefficient j costs (1+w*b_j²) + 2*s*(err_j+w*d*b_j).
        for iteration in range(2):
            dot=err+w*v*d[:,None,:]
            shift=np.where(dot<0,1.,-1.)
            cost=norm-2*abs(dot)
            cost[abs(q+shift)>levels]=np.inf
            g=(rows,np.argmin(cost,axis=1),ch)
            ds=np.where(cost[g]<0,shift[g],0.)
            q[g]+=ds
            err[g]+=ds
            d+=b[rows,g[1]]*ds
        score=step**2*(np.sum(err*err,axis=(1,2))+w*np.sum(d*d,axis=1))
        ok=score<best
        best[ok]=score[ok]
        codes[ok]=q[ok].astype('<i4')
        exps[ok]=code[ok]
    return codes.view('<u4'),exps
def fit(rows,normal,emphasis=1.):
    assert rows.dtype==np.uint32 and rows.shape==(len(normal),14)
    h=rows.view('<f2')
    assert np.isfinite(h).all() and not np.any(h[:,27]) and np.all(h[:,:3]>=0)
    dst=np.zeros((len(rows),6),'<u4')
    dst[:,:2].view('<f2')[:,:3]=h[:,:3]
    tint,u=gain(h[:,:3].astype(float))
    ac=h[:,3:27].reshape(-1,8,3).astype(float)
    y=ac@Y
    rg=(ac-y[:,:,None]*tint[:,None,:])[:,:,[0,2]]
    b=basis(unit(normal.astype(float)))[:,1:]
    l,ls=select(y[:,:,None],u,b,127,32,180,emphasis)
    c,cs=select(rg,u,b,7,16,178,emphasis)
    dst[:,1]|=(ls<<16)|(cs<<24)
    q=(l[:,:,0]&255)|((c[:,:,0]&15)<<8)|((c[:,:,1]&15)<<12)
    dst[:,2:]=q[:,::2]|(q[:,1::2]<<16)
    return dst
def measure(old,normal,angles,versions):
    ref=old.view('<f2')[:,:27].reshape(-1,9,3).astype(float)
    v=unit(np.cross(normal,np.random.default_rng(55687).standard_normal(normal.shape)))
    table={}
    for label,words in versions.items():
        coefs=decode(words)
        assert np.array_equal(coefs[:,0],ref[:,0])
        series=table[label]={}
        for a in angles:
            b=basis(normal*cos(a*pi/180)+v*sin(a*pi/180))
            def sample(c):return np.maximum(0.,np.einsum('ij,ijk->ik',b,c))
            real=sample(ref)
            y=real@Y
            error=sample(coefs)-real
            dy=error@Y
            series[str(a)]=dict(y=abs(dy).mean(),bias=dy.mean(),rgb=abs(error).mean(),p99=np.percentile(abs(error).mean(1),99),
                black=(y==0.).sum(),visibleZeros=((dy>1.e-5)&(y==0.)).sum(),dark=abs(error[y<=.01]).mean())
            print(label,a,' '.join('%.7f'%v for v in series[str(a)].values()),flush=True)
    return table
def run(tag,src,partner):
    grid,n=grid_normals(src)
    out=output(tag)
    q=np.random.default_rng(32143)
    rec=read(L/partner/'record.json')
    assert sha(L/partner/'stream.bin')==rec['sha'] and rec['leafFmt']=='rgb'
    mix=np.memmap(L/partner/'stream.bin','<u4','r')
    leaf=mix[mix[-2]:]
    pts=np.load(L/rec['leafPlan']/'sites.npy',mmap_mode='r')
    allTests={}
    for key,data,norm in [('grid',grid[grid[10]:grid[11]],n),('leaf',leaf[leaf[10]:-2],pts[:,3:])]:
        ix=q.choice(len(norm),48000,replace=False)
        a=data.reshape(-1,14)[ix]
        b=unit(norm[ix].astype(float))
        variants={'round':encode(a)}
        for w in (.25,1.,4.):
            variants[str(w)]=fit(a,b,w)
        allTests[key]=measure(a,b,[0,25,55,75],variants)
    write(out/'summary.json',dict(result=allTests,seed=32143,count=48000,input=sha(L/src/'stream.bin'),partner=rec['sha'],
            source=sha(D/'opponent_fit.py'),decoder=sha(D/'opponent.py')))
if __name__=='__main__':run(*sys.argv[1:])
