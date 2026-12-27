"""Day encode_day.panel_signal, retaining the same reduction order in memory."""
from collect import *
from textwrap import dedent
import inspect,encode_day

def verify_source():
    def section(fn):
        text=inspect.getsource(fn)
        match=text.index("for k in ('p','f'):")
        return dedent(text[text.rfind('\n',0,match)+1:text.index('begin=end',match)+9]).strip()
    assert section(encode_day.panel_signal).replace('value.tofile(dst)','output[current]=value')==section(filtered)
    stages=read(W/'topology/stages.json')
    assert sha(W/'topology/stages.json')==read(W/'complete/structure.json')['stages']
    def prove(d,files):
        assert sha(W/d/'outputs.json')==stages[d]
        record=read(W/d/'outputs.json')
        for v in files.split():assert record[d+'/'+v]==sha(W/d/v)
    prove('planes','uv.npy sites.npy')
    for k in ('p','f'):
        prove(k+'filter','allow.bin counts.csv')
        prove(k+'support','sites.bin')
        prove(k+'stencil','links.bin sizes.bin')
        prove(k+'volume','used.bin')

def filtered(data):
    verify_source()
    uv=np.load(W/'planes/uv.npy',mmap_mode='r')
    assert len(data)==len(uv)
    output=np.full((len(data),27),np.nan,dtype='<f4')
    begin=0
    report={}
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
            output[current]=value
        assert recorded==int(counts['kept'])
        report[k]=dict(links=recorded,samples=end-begin,effective=np.percentile(np.concatenate(eff),[0,10,50,90,100]),
                     filter=sha(proof/'allow.bin'))
        begin=end
    assert begin==len(data) and np.isfinite(output).all()
    return output,report
