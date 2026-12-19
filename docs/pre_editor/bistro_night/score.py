"""Compare aligned readbacks against a single independent set of Cycles EXRs."""
from compare import *
import csv
def tests(folder,poses):
    rows={r[0]:r[1:] for r in csv.reader((folder/'observed.csv').open()) if r[0] in poses}
    assert rows and read(folder/'exit.json')['rc']==0
    for key,r in rows.items():
        v=poses[key]
        assert r[:5]==['1920','1080','4','16','4096']
        assert np.allclose(np.array(r[5:14],float),[*v['position'],*v['rotationXYZW'],np.deg2rad(v['fov']),v['ev']],rtol=1.e-7,atol=1.e-7)
        assert r[14:18]==['3','1591','1','0'] and r[-1]=='0'
    return rows
def calc(working,linear,truth,hdr,base,reference):
    e=working-truth
    avg=lambda a:float(np.mean(a,dtype=np.float64))
    b=luma(working);a=luma(truth)
    high=(b-gaussian_filter(b,1.35))-(a-gaussian_filter(a,1.35))
    diff=np.log2(1+np.maximum(luma(linear),0)*4096)-np.log2(1+np.maximum(luma(hdr),0)*4096)
    result=dict(rgbMAE=avg(np.abs(e)),rmse=np.sqrt(avg(e**2)),bias=avg(b-a),
                mean=avg(b),logMAE=avg(np.abs(diff)),highMAE=avg(abs(high)),logRMS=np.sqrt(avg(diff**2)))
    if base is not None:
        selected=np.abs(working-base).max(-1)>=2
        result['difference']=avg(abs(working-base))
        result['pixels']=int(selected.sum())
        if result['pixels']>0:
            result['before']=avg(abs(base-truth)[selected])
            result['after']=avg(abs(e)[selected])
    if reference is not None:
        native=Image.fromarray(working.astype('uint8'))
        result['ownerMAE']=avg(abs(np.array(native.resize(reference.size,Image.Resampling.LANCZOS),'f')-np.asarray(reference,'f')))
    return result
# Diagnostic rectangles in the 960 x 540 previews. Only this comparison
# utility reads them. Use both the full view and localized differences.
sections={
    'metal':{'frontFender':(0,375,175,514),'chrome':(165,166,315,529),
             'rearFender':(525,372,907,540),'rack':(680,229,936,391)},
    'scooter':{'body':(234,117,700,423),'contact':(370,362,679,465)},
    'canopy':{'leftLamps':(152,294,269,435),'door':(652,228,877,378)},
    'glazing':{'lamps':(12,0,612,255),'reflectedChairs':(301,148,886,415)},
    'bookshop':{'lightBox':(428,221,521,320),'tint':(484,78,779,310)},
    'pharmacy':{'masonry':(41,20,384,363)},
}
def regions(k,view,reference):
    result={}
    for name,(l,t,r,b) in sections.get(k,{}).items():
        a=view[2*t:2*b,2*l:2*r]
        y=reference[2*t:2*b,2*l:2*r]
        def texture(data):
            v=luma(data)
            return float(np.abs(v-gaussian_filter(v,1.35)).mean())
        d=a-y
        result[name]=dict(mae=float(np.abs(d).mean()),rmse=float(np.sqrt(np.mean(d*d))),
                          bias=float(np.mean(luma(d))),detail=texture(a),targetDetail=texture(y))
    return result
def score(tag,study,anchor,*other):
    out=scratch(tag,2)
    offline=lab/study
    data=read(offline/'run.json')
    poses=data['cameras']
    assert data['size']==[1920,1080] and all(p['ev']==8 for p in poses.values())
    # Historical pilots used the original clipped shoulder. Compare
    # controls within that family separately from the review display.
    fn=softFilmic if anchor=='reviewFrames' else filmic
    names=[anchor,*other]
    records={name:tests(lab/name,poses) for name in names}
    results={name:{} for name in names}
    pins={}
    redisplay=[n for n in other] if anchor=='reviewFrames' else []
    owner=Image.open(target).convert('RGB')
    for k,pose in poses.items():
        if k not in records[anchor]:continue
        hdr=exr(offline/(k+'.exr'))
        assert np.isfinite(hdr).all()
        targetRGB=display(hdr,fn,pose['ev'])
        if tag.startswith('reference'):
            targetRGB.save(out/(k+'.png'))
            targetRGB.resize((960,540),Image.Resampling.LANCZOS).save(out/(k+'-small.png'))
        ref=np.array(targetRGB,'f')
        if k=='cafe':
            write(out/'registration.json',panels(targetRGB.resize(owner.size,Image.Resampling.LANCZOS),owner))
        base=None
        for name in names:
            if k not in records[name]:continue
            r=lab/name
            img=r/(k+'.png')
            native=r/(k+'.fp16')
            view=np.asarray(Image.open(img).convert('RGB'),'f')
            field=gl(native)
            assert np.isfinite(field).all() and np.min(field)>=0
            # Re-expose historical pilot buffers through the same shoulder
            # as the review. Keep the review itself a native GPU capture.
            if name in redisplay:view=np.asarray(display(field,fn,pose['ev']),'f')
            x=calc(view,field,ref,hdr,base,owner if k=='cafe' else None)
            if k in sections:x['local']=regions(k,view,ref)
            if name==anchor:base=view
            results[name][k]=x
            pins[name+'/'+k]=[sha(img),sha(native),sha(offline/(k+'.exr'))]
        print(k,*[round(results[n][k]['rgbMAE'],3) if k in results[n] else '-' for n in names],flush=True)
    aggregate={}
    for name,rows in results.items():
        keys=list(rows)
        def mean(source,entry):
            return {k:float(np.mean([source[v][k] for v in keys])) for k in entry}
        values=['rgbMAE','rmse','logMAE','logRMS','bias','highMAE']
        a=mean(rows,values)
        b=mean(results[anchor],values)
        aggregate[name]=dict(count=len(keys),mean=a,matchedAnchor=b,owner=rows['cafe']['ownerMAE'])
        print(name,len(keys),round(rows['cafe']['ownerMAE'],3),
              ' '.join('%s %.4f vs %.4f'%(k,a[k],b[k]) for k in ('rgbMAE','rmse','logMAE','bias','highMAE')))
    write(out/'report.json',dict(controls=names,offline=study,curve=fn.__name__,observations=results,
                                 regionsAt960x540=sections,summary=aggregate,pins=pins,
                                 native=[n for n in names if n not in redisplay],redisplayedFromLinear=redisplay))
if __name__=='__main__':score(*sys.argv[1:])
