"""Read linear buffers independently. Native images come from actual display targets."""
from display import *
from scipy.ndimage import gaussian_filter
def gl(path):
    return np.fromfile(path,'<f2').reshape(1080,1920,4)[::-1,:,:3].astype('f')
def luma(a):return a@np.array([.2126,.7152,.0722],'f')
def frame(a):
    y=luma(a)
    return dict(rgb=a.mean((0,1)).tolist(),percentiles=np.percentile(y,[1,10,25,50,75,90,99]),nearWhite=(a.min(2)>=254.5).mean(),
                nearBlack=(a.max(2)<=.5).mean(),anyClipped=(a.max(2)>=254.5).mean(),edge=np.abs(y-gaussian_filter(y,2)).mean().item())
def distance(a,b):
    y=luma(a);z=luma(b)
    return dict(rgbMAE=float(np.abs(a-b).mean()),lumaMAE=float(np.abs(y-z).mean()),lumaBias=float(np.mean(y-z)),
                blurMAE=[float(np.abs(gaussian_filter(y,w)-gaussian_filter(z,w)).mean()) for w in (1.5,5,16)])
def panels(outcome,src):
    x=np.array(outcome,dtype='f')
    y=np.array(src,dtype='f')
    return dict(distance=distance(x,y),render=frame(x),reference=frame(y))
def compare(tag,study,glrun,transfer='raw',*subset):
    out=scratch(tag)
    source=lab/study
    render=lab/glrun
    fn={'raw':raw,'agx':agx,'neutral':neutral,'filmic':filmic}[transfer]
    cfg=read(source/'run.json')
    stats={}
    for k in subset or cfg['cameras'].keys():
        if not (source/(k+'.exr')).is_file() or not (render/(k+'.fp16')).is_file():raise ValueError(k)
        a=exr(source/(k+'.exr'))
        b=gl(render/(k+'.fp16'))
        ev=cfg['cameras'][k]['ev']
        h=Image.open(render/(k+'.png')).convert('RGB')
        d=display(a,fn,ev)
        d.save(out/(k+'.png'))
        d.resize((960,540),Image.Resampling.LANCZOS).save(out/(k+'-small.png'))
        diff=np.max(np.abs(np.asarray(h,'f')-np.asarray(display(b,fn,ev),'f')),axis=2)
        assert np.isfinite(b).all() and b.min()>=0 and np.isfinite(a).all()
        s=panels(h,d)
        s['glDisplayCheck']=[diff.mean().item(),int(np.sum(diff>1)),int(diff.max())]
        s['logErrorEV']=float(np.mean(np.abs(np.log2(1+np.maximum(luma(a),0)*2**(ev+4))-np.log2(1+luma(b)*2**(ev+4)))))
        s['nativePeak']=b.max().item()
        s['cyclesPeak']=a.max().item()
        stats[k]=s
        print(k,round(s['distance']['rgbMAE'],2),np.round(s['render']['rgb'],1),np.round(s['reference']['rgb'],1),s['glDisplayCheck'],flush=True)
        if k=='cafe':
            orig=Image.open(target).convert('RGB')
            stats['ORCA_GEngine']=panels(h.resize(orig.size,Image.Resampling.LANCZOS),orig)
            stats['ORCA_Cycles']=panels(d.resize(orig.size,Image.Resampling.LANCZOS),orig)
    write(out/'measure.json',dict(native=glrun,cycles=study,transfer=transfer,metrics=stats))
if __name__=='__main__':compare(*sys.argv[1:])
