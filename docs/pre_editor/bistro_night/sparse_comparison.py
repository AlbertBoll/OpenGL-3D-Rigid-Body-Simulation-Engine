"""Stream a full reference readback against a second capture. Preserve every differing pixel."""
from paths import *
import observe, re
import numpy as np
import readback_match

def build(name,reference):
    assert re.fullmatch('[A-Za-z0-9]+',reference)
    # Run this when the original visual build is installed. Compare on
    # the same route later, without storing another complete image set.
    doc=lab/'unoptObserver/metadata.json'
    preserved=read(doc)
    assert sha(release/'assets/Shaders'/observe.frag)==sha(lab/'unoptObserver/Release/assets/Shaders'/observe.frag)
    original=observe.link
    def link(out,source,s,action,ref):
        assert ref==reference and action=='compare'
        before=r'''                        for(size_t j=0;j<size;j+=stride)
                            changed+=std::memcmp(reference.data()+j,pixels.data()+j,stride)!=0;'''
        after=r'''                        std::ofstream delta(test->name+extension+".delta",std::ios::binary);
                        for(size_t j=0;j<size;j+=stride){
                            if(std::memcmp(reference.data()+j,pixels.data()+j,stride)==0)continue;
                            auto index=static_cast<std::uint32_t>(j/stride);
                            delta.write(reinterpret_cast<const char*>(&index),sizeof(index));
                            delta.write(pixels.data()+j,stride);
                            ++changed;
                        }
                        delta.flush();
                        if(!delta)throw std::runtime_error("failed to retain actual differences");'''
        assert s.count(before)==1
        original(out,source,s.replace(before,after),action,ref)
        m=out/'metadata.json'
        m.rename(out/'link.json')
        data=read(out/'link.json')
        lookup={Path(k).name:(k,v) for k,v in preserved['inputs'].items()}
        new={}
        for k,h in data['inputs'].items():
            f=Path(k)
            if f.is_relative_to(out):
                assert f.name=='probe.obj'
                new[k]=h
            else:
                path,previous=lookup[f.name]
                assert h==previous==sha(path)==sha(k)
                new[path]=h
        data.update(inputs=new,linked=sha(out/'link.json'),preservation=sha(doc),sparse=sha(__file__))
        write(m,data)
    observe.link=link
    try:observe.build(name,'compare',reference)
    finally:observe.link=original

def restore(p,base,key,kind,n):
    f=p/(key+'.'+kind+'.delta')
    fmt='<f2' if kind=='fp16' else 'u1'
    raw=np.fromfile(base/(key+'.'+kind),fmt).reshape(-1,4)
    patch=np.fromfile(f,dtype=[('i','<u4'),('rgba',fmt,4)])
    assert f.stat().st_size==n*patch.dtype.itemsize and len(patch)==n
    index=patch['i'].astype(np.int64)
    assert np.all(np.diff(index)>0) and np.all(index<len(raw))
    before=raw[index].copy()
    assert np.all(np.any(
        before.view('u1').reshape(n,raw.itemsize*4)!=patch['rgba'].copy().view('u1').reshape(n,raw.itemsize*4),axis=1))
    diff=np.abs(before.astype('f')-patch['rgba'].astype('f'))
    assert np.isfinite(diff).all()
    raw[index]=patch['rgba']
    verify=dict(patch=sha(f),readback=hashlib.sha256(raw.tobytes()).hexdigest(),
        mae=float(diff[:,:3].sum(dtype='f8')/(len(raw)*3)),maximum=float(diff.max(initial=0)),
        changed=int(n),over1=int((diff.max(axis=1)>1).sum()),alpha=int((diff[:,3]!=0).sum()))
    if n:
        j=diff.max(axis=1).argmax()
        row,col=divmod(int(index[j]),1920)
        verify['peak']=dict(at=[col,1079-row],original=patch['rgba'][j],optimized=before[j])
    return raw.reshape(1080,1920,4)[::-1,:,:3].astype('f'),verify

def inspect(label,run,exact,reference):
    from score import calc,exr,display,Image,softFilmic
    try:readback_match.check(exact,run)
    except ValueError as e:
        if str(e)!='Images differ. Inspect before considering adoption.':raise
        print('Bitwise match failed. Quantifying all differences.',flush=True)
    prior=read(lab/exact/'result.json')
    assert prior['allFrames'] and len(prior['images'])==108
    out=scratch(label)
    p=lab/run
    base=lab/prior['first']
    assert prior['referenceShader']==sha(release/'assets/Shaders'/observe.frag)
    assert prior['shader']==sha(lab/'unoptObserver/Release/assets/Shaders'/observe.frag)
    assert prior['shader']!=prior['referenceShader']
    off=lab/reference
    positions=read(off/'run.json')['cameras']
    views={}
    detail={}
    owner=Image.open(target).convert('RGB')
    for name in prior['images']:
        if not name.endswith('.rgba'):continue
        key=name[:-5]
        def load(kind):
            file=key+'.'+kind
            r=prior['images'][file]
            assert r['source']==sha(base/file)
            x,detail[file]=restore(p,base,key,kind,r['changedPixels'])
            return x
        rgb=load('rgba')
        linear=load('fp16')
        if key in positions:
            assert positions[key]['ev']==8 and np.isfinite(linear).all() and np.min(linear)>=0
            hdr=exr(off/(key+'.exr'))
            expected=np.array(display(hdr,softFilmic,8),'f')
            views[key]=calc(rgb,linear,expected,hdr,None,owner if key=='cafe' else None)
    assert len(views)==len(positions)==25 and len(detail)==108
    totals={}
    for ext in ('rgba','fp16'):
        entries=[v for f,v in detail.items() if f.endswith('.'+ext)]
        totals[ext]=dict(buffers=len(entries),pixels=len(entries)*1080*1920,
             equal=sum(r['changed']==0 for r in entries),changed=sum(r['changed'] for r in entries),
             over1=sum(r['over1'] for r in entries),alpha=sum(r['alpha'] for r in entries),
             maximum=max(r['maximum'] for r in entries),mae=float(np.mean([r['mae'] for r in entries])))
    mean={k:float(np.mean([r[k] for r in views.values()])) for k in ('rgbMAE','rmse','logMAE','highMAE','bias')}
    matched=dict(offline=reference,count=len(views),mean=mean,owner=views['cafe']['ownerMAE'])
    print(totals,matched,flush=True)
    assert sum(e['changed'] for e in totals.values())==prior['changed']
    write(out/'result.json',dict(exact=sha(lab/exact/'result.json'),bitwiseEqual=prior['changed']==0,
        totals=totals,images=detail,reference=matched,observations=views))
if __name__=='__main__':
    if sys.argv[1]=='build':build(*sys.argv[2:])
    elif sys.argv[1]=='inspect':inspect(*sys.argv[2:])
    else:raise ValueError('expected build or inspect')
