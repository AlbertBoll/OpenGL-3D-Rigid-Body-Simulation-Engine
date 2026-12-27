"""Directional RGB in 24 bytes, for comparison with luminance and 40/56-byte RGB.
Luma predicts the AC terms from the unmodified RGB DC. Two signed
opponent residuals per term carry directional changes in chromaticity.
"""
from scaled_rgb import grid_normals
from common import *
from pack import basis,format_sh
# Half subnormals can leave a rounded-zero DC and a nonzero AC. Use a
# nonzero unit only to represent coefficients. Do not add it to the result.
def gain(dc):
    a=dc@Y
    tint=np.divide(dc,a[:,None],out=np.ones_like(dc),where=a[:,None]>0)
    return tint,np.maximum(2.**-22,a)
def quantize(values,unit,levels,rate,offset):
    a=np.max(abs(values),axis=1)/unit
    # The nearest exponent above the largest component stays in range.
    # Try up to three larger representable scales for smaller total error.
    candidate=np.ceil(rate*np.log2(np.maximum(a,2.**(-offset/rate)))).astype(int)+offset
    assert candidate.min()>=0 and candidate.max()<=255,(candidate.min(),candidate.max(),a.max())
    best=np.full(len(values),np.inf)
    packed=np.empty(values.shape,'<i4')
    scale=np.empty(len(values),'<u4')
    for k in range(4):
        code=np.minimum(candidate+k,255)
        step=(unit*np.exp2((code-offset)/rate)/levels)[:,None]
        q=np.rint(values/step)
        assert abs(q).max()<=levels
        error=np.sum((values-step*q)**2,axis=1)
        take=error<best
        best[take]=error[take]
        packed[take]=q[take].astype('<i4')
        scale[take]=code[take]
    return packed.view('<u4'),scale
def encode(rows):
    assert rows.dtype==np.uint32 and rows.shape[1]==14
    h=rows.view('<f2')
    assert np.isfinite(h).all() and not np.any(h[:,27]) and np.all(h[:,:3]>=0)
    count=len(rows)
    dst=np.zeros((count,6),'<u4')
    dst[:,:2].view('<f2')[:,:3]=h[:,:3]
    tint,unit=gain(h[:,:3].astype(float))
    ac=h[:,3:27].reshape(-1,8,3).astype(float)
    y=ac@Y
    # Both residual axes are orthogonal to Y. No quantization of the two
    # chroma coordinates affects linear luma before the final positivity test.
    rg=(ac-y[:,:,None]*tint[:,None,:])[:,:,[0,2]]
    l,ls=quantize(y,unit,127,32,180)
    c,cs=quantize(rg.reshape(-1,16),unit,7,16,178)
    dst[:,1]|=(ls<<16)|(cs<<24)
    q=(l&255)|((c[:,::2]&15)<<8)|((c[:,1::2]&15)<<12)
    dst[:,2:]=q[:,::2]|(q[:,1::2]<<16)
    return dst
def decode(words):
    assert words.shape[1]==6 and words.dtype==np.uint32
    dc=words[:,:2].view('<f2')[:,:3].astype(float)
    assert np.isfinite(dc).all() and np.min(dc)>=0
    tint,unit=gain(dc)
    q=words[:,2:].view('<u2').astype(int)
    def extract(bits,shift):
        sign=1<<(bits-1)
        v=(((q>>shift)&(2*sign-1))^sign)-sign
        assert np.min(v)>-sign
        return v
    scaley=unit*np.exp2((((words[:,1]>>16)&255).astype(int)-180)/32)/127
    scalec=unit*np.exp2(((words[:,1]>>24).astype(int)-178)/16)/7
    y=extract(8,0)*scaley[:,None]
    r=extract(4,8)*scalec[:,None]
    b=extract(4,12)*scalec[:,None]
    g=-(Y[0]*r+Y[2]*b)/Y[1]
    ac=y[:,:,None]*tint[:,None,:]+np.stack([r,g,b],axis=2)
    assert np.max(abs(ac@Y-y))<1.e-8
    return np.concatenate([dc[:,None,:],ac],axis=1)
def compact(rows,normal):
    a=rows.view('<f2')[:,:27].reshape(-1,9,3)
    q=format_sh(a.astype(float),normal,'compact').view('<f2').astype(float)
    tint=q[:,:3]/np.maximum(1.e-8,q[:,:3]@Y)[:,None]
    return np.concatenate([q[:,None,:3],q[:,3:11,None]*tint[:,None,:]],axis=1)
def evaluate(name,base,normal):
    import scaled_rgb as wide
    from math import sin,cos,pi
    rng=np.random.default_rng(55687)
    v=unit(np.cross(normal,rng.standard_normal(normal.shape)))
    ref=base.view('<f2')[:,:27].reshape(-1,9,3).astype(float)
    variants=dict(luma=compact(base,normal),rgb10=wide.decode(wide.encode(base)),opponent=decode(encode(base)))
    results={}
    for a in [0.,25.,55.,75.]:
        d=basis(normal*cos(a*pi/180.)+v*sin(a*pi/180.))
        def light(x):return np.maximum(0.,np.einsum('ij,ijk->ik',d,x))
        orig=light(ref)
        y=orig@Y
        table=results[int(a)]={}
        for key,coef in variants.items():
            test=light(coef)
            err=abs(test-orig)
            ld=abs((test-orig)@Y)
            black=y==0.
            dark=y<=.01
            row=table[key]=dict(y=ld.mean(),rgb=err.mean(),dark=err[dark].mean(),p99=np.percentile(err.mean(1),99),
                   visibleZeros=int(np.sum((test@Y>.00001)&black)),bias=((test-orig)@Y).mean())
            print(name,a,key,' '.join('%.7f'%v for v in row.values()),flush=True)
    return results
def explore(tag,source,partner):
    dest=output(tag)
    grid,n=grid_normals(source)
    idx=np.random.default_rng(32143)
    rec=read(L/partner/'record.json')
    assert sha(L/partner/'stream.bin')==rec['sha'] and rec['leafFmt']=='rgb'
    mix=np.memmap(L/partner/'stream.bin','<u4','r')
    leaf=mix[mix[-2]:]
    pts=np.load(L/rec['leafPlan']/'sites.npy',mmap_mode='r')
    result={}
    for key,full,norm in [('grid',grid[grid[10]:grid[11]],n),('leaf',leaf[leaf[10]:-2],pts[:,3:])]:
        indexes=idx.choice(len(norm),48000,replace=False)
        result[key]=evaluate(key,full.reshape(-1,14)[indexes],unit(norm[indexes].astype(float)))
    write(dest/'comparison.json',dict(result=result,grid=sha(L/source/'stream.bin'),regions=rec['sha'],
          count=48000,seed=32143,script=sha(D/'opponent.py')))
if __name__=='__main__':explore(*sys.argv[1:])
