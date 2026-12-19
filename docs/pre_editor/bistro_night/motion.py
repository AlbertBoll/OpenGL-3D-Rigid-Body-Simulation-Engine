"""Compare changes over the exact lateral track with independent Cycles images."""
from score import *

keys=('pan00','pan04','glazing','pan12','pan16')
def motion(tag,reference,*runs):
    out=scratch(tag)
    camera=read(lab/reference/'run.json')['cameras']
    step=np.linalg.norm(np.diff([camera[k]['position'] for k in keys],axis=0),axis=1)
    assert np.allclose(step,.09)
    assert all(camera[k]['rotationXYZW']==camera['glazing']['rotationXYZW'] and
               camera[k]['fov']==camera['glazing']['fov'] and camera[k]['ev']==8 for k in keys)
    for run in runs:assert set(keys)<=tests(lab/run,camera).keys()
    regions={'full':(0,0,960,540),**sections['glazing']}
    data={run:{name:[] for name in regions} for run in runs}
    previous={}
    pins={}
    def transform(name,key):
        path=lab/name/(key+('.exr' if name==reference else '.fp16'))
        a=exr(path) if name==reference else gl(path)
        pins[name+'/'+key]=sha(path)
        assert np.isfinite(a).all()
        # Use one transfer function for both original and review pilots.
        return np.asarray(display(a,softFilmic,8),'i2')
    def mean(a):return float(np.mean(np.abs(a),dtype=np.float64))
    for k in keys:
        nextImages={r:transform(r,k) for r in [reference,*runs]}
        for run in runs:
            for name,(l,t,r,b) in regions.items():
                crop=np.s_[t*2:b*2,l*2:r*2]
                result=dict(frame=k,still=mean(nextImages[run][crop]-nextImages[reference][crop]))
                if previous:
                    change=nextImages[run][crop]-previous[run][crop]
                    truth=nextImages[reference][crop]-previous[reference][crop]
                    result.update(motion=mean(change),offlineMotion=mean(truth),deltaError=mean(change-truth))
                data[run][name].append(result)
        previous=nextImages
    summary={}
    for run in runs:
        summary[run]={}
        for name,rows in data[run].items():
            summary[run][name]={k:float(np.mean([v[k] for v in rows if k in v]))
                                for k in ('still','motion','offlineMotion','deltaError')}
            print(run,name,*[round(v,4) for v in summary[run][name].values()])
    write(out/'report.json',dict(reference=reference,track=keys,metres=step,curve='softFilmic',ev=8,
                                 regionsAt960x540=regions,records=data,summary=summary,pins=pins))
if __name__=='__main__':motion(*sys.argv[1:])
