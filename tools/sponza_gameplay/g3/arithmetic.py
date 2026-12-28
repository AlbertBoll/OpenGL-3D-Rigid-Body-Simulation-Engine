"""Float32 contraction check for the installed, signed opponent representation."""
from evidence import G2,W,read,sha,put,pin
from pathlib import Path
import numpy as np
import sys

def tests(label):
    rec=read(G2/'package02/package.json')
    pin(G2/'complete/structure.json',rec['config'])
    pf=read(G2/'complete/structure.json')
    grid,tree=pf['grid'],pf['tree']
    data=next((G2/'package02').glob('*.gehf'))
    pin(data,rec['gehf'])
    rng=np.random.default_rng(31397)
    results={}
    for name,offset,count,k in [('planes',56+4*grid[10],grid[7],3),
        ('cellplan',56+4*grid[2]+4*tree[10],tree[15],1),
        ('coverflow',56+4*grid[2]+4*tree[10]+24*tree[15],tree[5]-tree[15],1)]:
        packed=np.memmap(data,'<u4','r',offset=offset,shape=(count,6))
        import hashlib
        assert hashlib.sha256(packed).hexdigest()==rec['encoding'][name]['sha']
        N=65536
        ix=rng.integers(0,count,size=(N,k))
        rows=packed[ix]
        dc=rows[...,:2].copy().view('<f2')[...,:3].astype('f')
        m=dc@np.array([.2126,.7152,.0722],'f')
        t=np.divide(dc,m[...,None],out=np.ones_like(dc),where=m[...,None]>0)
        s=rows[...,1].copy().reshape(N,k,1).view('u1')[...,2:].astype('f')
        scales=np.maximum(m,2.**-22)[...,None]*np.exp2((s-np.array([180,178],'f'))/np.array([32,16],'f'))
        y=t*(scales[...,:1]/127)
        rb=scales[...,1:]/7
        c=rows[...,2:].copy().view('<u2')
        def signed(n,length):return ((n.astype('i')+length)%(2*length)-length).astype('f')
        code=np.stack([signed(c,128),signed(c>>8,8),signed(c>>12,8)],axis=3)
        w=rng.random((N,k),dtype='f')
        w/=w.sum(1,keepdims=True)
        def expand(code,y,rb):
            r,b=np.moveaxis(code[...,1:]*rb,-1,0)
            return y*code[...,:1]+np.stack([r,(-.2126*r-.0722*b)/.7152,b],-1)
        rgb=expand(code,y[:,:,None],rb[:,:,None])
        sh=(rgb*w[...,None,None]).sum(1)
        errors=[]
        for _ in range(2):
            v=rng.standard_normal((N,3),dtype='f')
            x,y1,z=(v/np.linalg.norm(v,axis=-1)[:,None]).T
            basis=np.stack([.48860251*y1,.48860251*z,.48860251*x,1.09254843*x*y1,
                            1.09254843*y1*z,.31539157*(3*z*z-1),1.09254843*x*z,.54627422*(x*x-y1*y1)],axis=1)
            base=.28209479*(dc*w[...,None]).sum(1)
            old=base+.48860251*(sh[:,0]*y1[:,None]+sh[:,1]*z[:,None]+sh[:,2]*x[:,None])
            old+=1.09254843*(sh[:,3]*(x*y1)[:,None]+sh[:,4]*(y1*z)[:,None]+sh[:,6]*(x*z)[:,None])
            old+=sh[:,5]*basis[:,5:6]+sh[:,7]*basis[:,7:]
            a=code*basis[:,None,:,None]
            new=((.28209479*dc+expand(a[:,:,:4].sum(2)+a[:,:,4:].sum(2),y,rb))*w[...,None]).sum(1)
            assert new.dtype==old.dtype==np.float32
            error=np.abs(new.clip(min=0)-old.clip(min=0))
            assert np.isfinite(error).all() and np.all(error<.00001*np.maximum(1,np.max(dc,axis=(1,2))[:,None]))
            errors.append(error)
        e=np.vstack(errors)
        results[name]=dict(vectors=len(e),siteCount=k,maximum=e.max(),mean=e.mean(),p99=np.quantile(e,.99))
        print(name,results[name])
    put(W/label,dict(gehf=rec['gehf'],archived=sha(G2/'package02/package.json'),seed=31397,checks=results,
                   script=sha(Path(__file__))))

if __name__=='__main__':tests('contraction.json')
