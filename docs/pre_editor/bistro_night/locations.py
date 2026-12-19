"""Revisit every pose recorded by the accepted appearance regression observer.
Geometry, rotation and focal length travel together. All Night poses share one exposure."""
from paths import *
import math,csv
def collect(tag):
    out=scratch(tag)
    base=lab.parent/'gpu-residency/runs/obsBaseFinalB'
    names=read(base/'views.json')
    ev=read(lab/'choices/poses.json')['cafe']['ev']
    poses={}
    with (base/'motion.csv').open(newline='') as f:
        for row in csv.reader(f):
            if row[0]!='route':continue
            i=int(row[1])
            if i<0 or i>=len(names):continue
            k='legacy'+names[i].lower()
            t=list(map(float,row[3:11]))
            assert math.isclose(math.hypot(*t[3:7]),1,abs_tol=1.e-5)
            p=dict(position=t[:3],rotationXYZW=t[3:7],fov=math.degrees(t[7]),ev=ev)
            if k in poses:assert poses[k]==p
            poses[k]=p
    assert len(poses)==len(names) and poses['legacyshow']==poses['legacyreturn']
    poses['cafe']=read(lab/'choices/poses.json')['cafe']
    write(out/'poses.json',poses)
    write(out/'inputs.json',{k:sha(base/k) for k in ('motion.csv','views.json')})
    print(len(poses),'poses at EV',ev)
if __name__=='__main__':collect(sys.argv[1])
