"""Controlled display-only study on the same HDR data and exposure for every pose."""
from compare import *
a,b,c,d,e=2.51,.03,2.43,.59,.14
atWhite=(a+b)/(c+d+e)
slope=((2*a+b)-atWhite*(2*c+d))/(c+d+e)
rangeWhite=1-atWhite
ratio=slope/rangeWhite
def paper(x):
    return x*(a*x+b)/(x*(c*x+d)+e)
def sqrtShoulder(x):
    z=1-rangeWhite/np.sqrt(1+2*ratio*np.maximum(x-1,0))
    return np.where(x>1,z,paper(x))
def logShoulder(x):
    z=1-rangeWhite/(1+ratio*np.log(np.maximum(x,1)))
    return np.where(x>1,z,paper(x))
def run(tag,source):
    out=scratch(tag)
    test=np.geomspace(1.e-6,65504*2**16,40000)
    methods=dict(film=paper,root=sqrtShoulder,log=logShoulder)
    for f in methods.values():
        curve=f(test)
        assert np.isfinite(curve).all() and (np.diff(curve)>=0).all()
        assert abs((f(1.+1.e-6)-f(1.-1.e-6))*5.e5-slope)<1.e-6
    owner=Image.open(target).convert('RGB')
    result={}
    for key in ['cafe','bookshop','pharmacy','metal','glazing']:
        inputFile=lab/source/(key+'.fp16')
        x=gl(inputFile)*256
        baseline=Image.open(inputFile.with_suffix('.png'))
        comparison=np.asarray(baseline,dtype='i2')
        rows={}
        for name,f in methods.items():
            image=Image.fromarray(np.rint(raw(f(x),0)).astype('u1'))
            pixels=np.asarray(image,dtype='i2')
            changed=abs(pixels-comparison)
            metric=dict(white=int((pixels.min(-1)==255).sum()),clipped=int((pixels.max(-1)==255).sum()),
                        nearWhite=int((pixels.min(-1)>=250).sum()),delta=changed.mean().item(),peak=int(changed.max()))
            if key=='cafe':
                metric['target']=distance(np.array(image.resize(owner.size,Image.Resampling.LANCZOS),'f'),np.array(owner,'f'))
            if key in ('bookshop','pharmacy','cafe'):
                image.resize((960,540),Image.Resampling.LANCZOS).save(out/(key+name+'.png'))
            rows[name]=metric
        result[key]=dict(source=sha(inputFile),methods=rows)
        print(key,[(name,v['white'],v['nearWhite'],round(v['delta'],5),round(v.get('target',{}).get('rgbMAE',0),4)) for name,v in rows.items()])
    scale=[0.18,1.,2.,4.,8.,16.,32.,64.,128.,256.]
    write(out/'report.json',dict(exposure=8,white=atWhite,slope=slope,gain=ratio,levels=scale,
            encoding={name:np.rint(raw(f(np.array(scale)),0)) for name,f in methods.items()},results=result))
if __name__=='__main__':run(*sys.argv[1:])
