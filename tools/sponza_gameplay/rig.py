"""Registration, rig and per-role calibration. No field or capture from a different light setup."""
from fixtures import *

DETAIL={
    'Floor lanterns':([2.14,.58,1.27],[.542,.352,2.13],32),
    'Hanging lanterns':([-3.68,2.88,5.62],[-1.853,4.16,4.7394],42),
    'Lion relief':([-7.15,1.68,.46],[-14.1,1.99,.05],38),
    'Grazing paving':([5.8,.28,.42],[-8.05,.52,.15],25)
}

def pose(eye,target):
    z=unit(np.subtract(eye,target))
    x=unit(np.cross([0,1,0],z))
    return np.column_stack((x,np.cross(z,x),z,eye))

def cameras():
    src=read(CINE/'inspect-final/native-night-final-scene.json')['cameras']
    out={name:src[name] for name in ['Moon Court','Silk Arcade','Gate','PhysCamera003']}
    for name,(p,t,f) in DETAIL.items():
        out[name]=dict(matrix=pose(p,t),vfov=math.degrees(2*math.atan(36*9/(32*f))),
                       clips=[.025,500.],projection=[[0,0,0],[0,0,0]])
    return out

def build_rig(mode='C',sample=False):
    measured=read(WORK/'comparison/comparison.json')
    rows=[]
    for i,p in enumerate(owners()):
        if sample and i not in [HANGING,FLOOR]:continue
        floor=i>=23
        std=FLOOR if floor else HANGING
        fit=measured[str(std)][mode]
        scale=dimensions(i)[0]/dimensions(std)[0]
        energy=p['Le'][0]/owners()[std]['Le'][0]
        color=np.array(p['Le'])/p['Le'][0]
        visible=min(64.,fit['Le'][0]*energy)
        light=None
        if mode=='C':
            q=fit['point']
            # Uniform size changes preserve radiance at proportionate distances:
            # when R and d scale by s, I must scale by s for the native 80/d law.
            light=dict(enabled=True,castShadows=False,color=color.tolist(),kind='Point',
                 intensity=q['intensity']*scale*energy,range=q['range']*scale,
                 attenuation=dict(distance='Quadratic',fadeStartFraction=q['fadeStart']))
        old,unused=control(i)
        rows.append(dict(index=i,role=p['role'],original=old,position=p['center'],
                        emission=(visible*color).tolist(),light=light,scale=scale,
                        geometry={k:v.tolist() for k,v in placed(i,mode).items()}))
    return rows

def manifest(out,sample):
    inputs()
    modes=['B','C'] if sample else ['C']
    put(out/'fixtures.json',dict(source=extracted()[0]['input'],finish=FINISH,detail=DETAIL,
                     configs={m:build_rig(m,sample) for m in modes}))

if __name__=='__main__':manifest(fresh(sys.argv[1]),sys.argv[2]=='pair')
