"""Compare individual changes in the same lighting bake without presentation or encoding changes."""
from compare import *
def checks(out,baseline,reference,*runs):
    summaries={}
    readback=lambda k,v:np.array(Image.open(lab/k/(v+'.png')).convert('RGB'),'f')
    for k in (baseline,*runs):
        rows={}
        for view in ('cafe','terrace','glazing','masonry','street','scooter','lane','match'):
            if not (lab/k/(view+'.png')).exists():continue
            current=readback(k,view)
            base=readback(baseline,view)
            actual=readback(reference,view) if (lab/reference/(view+'.png')).exists() else None
            if view=='match':
                def shrink(a):return np.asarray(Image.fromarray(a.astype('uint8')).resize((1200,675),Image.Resampling.LANCZOS),'f')
                actual=np.array(Image.open(target).convert('RGB'),'f')
                current=shrink(current)
                base=shrink(base)
            diff=np.abs(base-current)
            y=luma(current)
            result=dict(absoluteToBase=float(diff.mean()),codes10=int((diff.max(-1)>=10).sum()),peak=float(diff.max()),
                        mean=float(y.mean()),darkPercent=float((y<8).mean()*100),nearWhitePercent=float((current.min(-1)>250).mean()*100))
            if actual is not None:
                ae=np.abs(actual-current)
                result.update(rgbMAE=float(ae.mean()),p99=float(np.percentile(ae,99)),rmse=float(np.sqrt((ae**2).mean())),
                              lumaBias=float((y-luma(actual)).mean()))
            rows[view]=result
            print(k,view,np.round([result['absoluteToBase'],result.get('rgbMAE',0),result.get('rmse',0),result['mean'],result['darkPercent']],3),flush=True)
        summaries[k]=rows
    write(out/'metrics.json',dict(base=baseline,cycles=reference,runs=summaries))
if __name__=='__main__':checks(scratch(sys.argv[1]),*sys.argv[2:])
