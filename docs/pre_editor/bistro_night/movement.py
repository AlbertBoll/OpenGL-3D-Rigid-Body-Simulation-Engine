"""Translate the camera across the glass and retain a few matched poses for Cycles."""
from paths import *
import numpy as np
from scipy.spatial.transform import Rotation
def route(tag):
    out=scratch(tag)
    cams=read(lab/'choices/poses.json')
    camera=cams['glazing']
    p=np.asarray(camera['position'])
    x=Rotation.from_quat(camera['rotationXYZW']).apply([1,0,0])
    sequence={}
    for i in range(17):
        sequence['pan%02d'%i]=dict(camera,position=(p+x*((i-8)*.0225)).tolist())
    assert sequence['pan08']==camera
    matched={**cams,**{k:v for k,v in sequence.items() if k in ('pan00','pan04','pan12','pan16')}}
    sequence['cafe']=cams['cafe']
    write(out/'poses.json',sequence)
    write(out/'matched.json',matched)
    write(out/'path.json',dict(cameras=sha(lab/'choices/poses.json'),delta=x*.0225,offsets=list(range(-8,9))))
if __name__=='__main__':route(sys.argv[1])
