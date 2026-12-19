"""Compare standardized global display operators on one unmodified linear buffer."""
from compare import *
def evaluate(tag,source):
    out=scratch(tag)
    a=gl(lab/source/'cafe.fp16')
    b=Image.open(target).convert('RGB')
    y=np.array(b.resize((480,270),Image.Resampling.LANCZOS),'f')
    stats={'NVIDIA':frame(y)}
    def thumbnail(a):
        a=a.reshape(270,4,480,4,3)
        return a.mean((1,3))
    for op in (raw,filmic,neutral,agx):
        scores=[]
        # Stratified samples in display space for the low-resolution scan.
        for ev in np.arange(5,10.25,.25):
            v=sum(op(a[i::4,j::4],ev) for i,j in [(0,2),(2,3),(1,0),(3,1)])*.25
            f=frame(v)
            score=np.abs(v-y).mean()
            scores.append(dict(ev=float(ev),rgbMAE=score.item(),**f))
        best=min(scores,key=lambda x:x['rgbMAE'])
        h=display(a,op,best['ev'])
        h.resize((960,540),Image.Resampling.LANCZOS).save(out/(op.__name__+'.png'))
        s=panels(h.resize(b.size,Image.Resampling.LANCZOS),b)
        stats[op.__name__]=dict(scan=scores,selected=best['ev'],full=s)
        print(op.__name__,best['ev'],s['distance']['rgbMAE'],np.round(s['render']['rgb'],2),np.round(s['render']['percentiles'],1))
    write(out/'comparison.json',stats)
if __name__=='__main__':evaluate(*sys.argv[1:])
