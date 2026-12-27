"""Apply the accepted visible-neighbor weights, then fit the existing signed Day encodings."""
from field import *
from pack import format_sh,basis
from opponent_fit import fit,decode
from common import unit,Y

def panel_signal(out,label):
    """One pass, from original values only. Recompute footprints after true-face trimming."""
    data,xyz=solved(label)
    assert read(W/label/'result.json')['job']=='planes'
    uv=np.load(W/'planes/uv.npy',mmap_mode='r')
    assert len(data)==len(uv)
    begin=0
    report={}
    with (out/'panel.f32').open('xb') as dst:
        for k in ('p','f'):
            folder=W/(k+'stencil')
            proof=W/(k+'filter')
            sizes=np.fromfile(folder/'sizes.bin','<u4').astype('i')
            link=np.memmap(folder/'links.bin','<i4','r')
            offset=np.r_[0,np.cumsum(sizes)]
            assert offset[-1]==len(link)
            ok=np.fromfile(proof/'allow.bin','u1')
            counts=next(csv.DictReader((proof/'counts.csv').open()))
            assert int(counts['original'])==len(link) and not int(counts['failed'])
            used=np.fromfile(W/(k+'volume/used.bin'),'u1').astype(bool)
            remap=np.full(len(used),-1,'i')
            end=begin+int(used.sum())
            remap[used]=np.arange(begin,end)
            raw=np.memmap(W/(k+'support/sites.bin'),'<f4','r').reshape(-1,9)
            assert np.array_equal(raw[used,:2],uv[begin:end])
            flags=raw[used,8].view('<u4')
            recorded=0
            eff=[]
            for j in range(0,len(sizes),8192):
                sl=slice(j,j+8192)
                a=np.repeat(remap[sl],sizes[sl])
                start=offset[j]
                idx=np.arange(start,start+len(a))
                keep=((ok[idx>>3]>>(idx&7))&1)>0
                a=a[keep]
                b=remap[link[idx[keep]]]
                recorded+=len(b)
                current=remap[sl][used[sl]]
                n=len(current)
                if not n:
                    assert not len(b)
                    continue
                assert (a>=0).all() and (b>=0).all() and np.array_equal(current,np.arange(n)+current[0])
                ia=a-current[0]
                delta=uv[a]-uv[b]
                rr=np.einsum('ij,ij->i',delta,delta)
                nearest=np.full(n,.25**2,'f')
                np.minimum.at(nearest,ia,rr)
                width=np.minimum(.28,np.maximum(.032,np.sqrt(nearest)*1.6))
                width=np.where(flags[current-begin]>0,width*.72,width)
                w=np.exp(-.5*rr/(width[ia]**2))
                var=data[a,28]**2+data[b,28]**2
                ratio=(data[a,27]-data[b,27])**2/(2.55**2*var+1.e-25)
                w/=1.+ratio*ratio
                w[(data[a,27]<=0)|(data[b,27]<=0)]=0
                count=np.bincount(ia,minlength=n)
                norm=1.+np.bincount(ia,w,minlength=n)
                eff.append(norm**2/(1.+np.bincount(ia,w*w,minlength=n)))
                accum=data[current,:27].astype(float)
                if len(b):
                    take=count>0
                    accum[take]+=np.add.reduceat(data[b,:27]*w[:,None],(count.cumsum()-count)[take],axis=0,dtype=float)
                value=(accum/norm[:,None]).astype('<f4')
                assert np.isfinite(value).all() and not np.any(value[data[current,27]==0]!=data[current[data[current,27]==0],:27])
                value.tofile(dst)
            assert recorded==int(counts['kept'])
            report[k]=dict(links=recorded,samples=end-begin,effective=np.percentile(np.concatenate(eff),[0,10,50,90,100]),
                         filter=sha(proof/'allow.bin'))
            begin=end
        assert begin==len(data) and dst.tell()==len(data)*27*4
    return np.memmap(out/'panel.f32','<f4','r').reshape(-1,27),xyz,report

def opponent(out,label):
    doc=read(W/label/'result.json')
    panel=doc['job']=='planes'
    if panel:data,xyz,report=panel_signal(out,label)
    else:
        data,xyz=solved(label)
        assert read(W/doc['job']/'plan.json')['job']=='regions'
        report={}
    count=len(data)
    base_ok=np.zeros(count,bool)
    total=0.;peak=0.
    with (out/'sh.bin').open('xb') as f:
        for i in range(0,count,16384):
            sl=slice(i,i+16384)
            a=data[sl,:27].reshape(-1,9,3).astype(float)
            n=unit(xyz[sl,3:].astype(float))
            raw=format_sh(a,n,'rgb')
            comp=fit(raw,n,1.)
            reconstructed=decode(comp)
            assert np.isfinite(reconstructed).all()
            b=basis(n)
            def error(coefs):
                diff=coefs-a
                # Exact mean-square error over the sphere via orthonormality,
                # with the same emphasis on the actual receiver as fit().
                anchor=np.einsum('ij,ijk->ik',b,diff)
                angular=np.einsum('ijk,ijk->i',diff,diff)/(4*np.pi)
                norm=np.einsum('ij,ij->i',anchor,anchor)
                return angular,norm
            e,r=error(reconstructed)
            total+=float((e+r).sum())
            peak=max(peak,float(np.sqrt(r.max())))
            # A complete root with just one tap already has that identical
            # tap in GELM. Measure both representations against the same
            # unquantized values. This is never used for split regions.
            if not panel:
                flat=format_sh(a,n,'compact').view('<f2').astype(float)
                tint=flat[:,:3]/np.maximum(1.e-8,flat[:,:3]@Y)[:,None]
                direct=np.concatenate([flat[:,None,:3],flat[:,3:11,None]*tint[:,None,:]],axis=1)
                x,y=error(direct)
                base_ok[sl]=(x<=e)&(y<=r)
            comp.tofile(f)
            if i%524288==0:print('packed',i,count,flush=True)
    if not panel:
        plan=read(W/doc['job']/'plan.json')
        path=W/'cells'
        assert sha(path/'sites.bin')==plan['original']
        root=np.memmap(path/'roots.bin','<u4','r').reshape(-1,5)[:,1]
        ids=root[root>=2**31]&np.uint32(0x7fffffff)
        keep=np.ones(count,bool)
        keep[ids]=~base_ok[ids]
        np.save(out/'keep.npy',keep)
        report.update(directEqualOrBetter=int((~keep).sum()),keep=sha(out/'keep.npy'))
    report.update(solve=label,count=count,samples=doc['sites'],coefficients=sha(out/'sh.bin'),
        source=sha(W/label/'result.json'),maxAnchoredRGB=peak,meanSquared=total/count)
    write(out/'encode.json',report)
    print(report,flush=True)

if __name__=='__main__':opponent(Path(sys.argv[1]),sys.argv[2])
