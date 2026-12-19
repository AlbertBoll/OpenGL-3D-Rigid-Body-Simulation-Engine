"""Reconstruction quality in physical units, free of exposure, normal maps and BRDF."""
from paths import *
from PIL import Image
import numpy as np
def data(path):
    rgb=np.fromfile(path,'<f4').reshape(-1,128,128,3)
    return rgb@np.array([.2126,.7152,.0722],'f')
def table(out,reference,*studies):
    ref=lab/reference
    truth=data(ref/'truth.rgb')
    sites=np.fromfile(ref/'points.u32','<u4').reshape(-1,128,128,5)
    per=np.fromfile(ref/'sources.f','<f4').reshape(*truth.shape,-1)
    rows=read(lab/'samples/points.json')
    assert len(truth)==len(rows)
    results={}
    for k,s in enumerate(rows):
        valid=sites[k,:,:,4]!=0xffffffff
        safe=np.flatnonzero(valid)
        signal=truth[k][valid]
        denom=max(1.e-15,signal.sum(dtype=float))
        shares=np.sum(per[k][valid],axis=0,dtype=float)/denom
        keys=np.argsort(-shares)
        results[s]=dict(n=len(signal),range=np.percentile(signal,[1,50,99]),lights=np.stack([keys[:10],shares[keys[:10]]],axis=1))
        print(s,'mean Q',round(signal.mean(),7),'active',sum(shares>0),'largest',keys[:3],np.round(shares[keys[:3]],3),flush=True)
    for name in [reference,*studies]:
        candidate=truth if name==reference else data(lab/name/'test.rgb')
        panels=[]
        for k,s in enumerate(rows):
            valid=sites[k,:,:,4]!=0xffffffff
            signal=truth[k][valid]
            delta=candidate[k][valid]-signal
            error=np.mean(np.abs(delta))/signal.mean()
            signed=np.mean(delta)/signal.mean()
            dark=signal<np.percentile(signal,10)
            row=results[s][name]=dict(normalizedL1=error,bias=signed,darkDecileBias=np.mean(delta[dark])/signal.mean() if dark.any() else 0,
                                       peakToMean=np.max(abs(delta))/signal.mean(),rmse=np.sqrt(np.mean(delta**2)))
            panels.append(np.uint8(np.clip(candidate[k]/np.max(signal),0,1)*255+.5))
            if name!=reference:print(name,s,np.round([row[f] for f in ('normalizedL1','bias','darkDecileBias','peakToMean')],3))
        # Diagnostic incident radiance only. Same scale per location across all methods.
        strip=Image.fromarray(np.concatenate(panels,axis=1))
        strip.resize((2*strip.width,2*strip.height),Image.Resampling.NEAREST).save(out/(name+'.png'))
    write(out/'report.json',results)
if __name__=='__main__':table(scratch(sys.argv[1]),*sys.argv[2:])
