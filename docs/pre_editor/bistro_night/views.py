"""Fixed world-space camera options for the comparison and the close-contact checks."""
from paths import *
import numpy as np
from scipy.spatial.transform import Rotation
def aim(eye,look,fov):
    d=np.array(look)-np.array(eye)
    yaw=np.arctan2(-d[0],-d[2])
    pitch=np.arcsin(d[1]/np.linalg.norm(d))
    rot=Rotation.from_euler("YX",[yaw,pitch]).as_quat()
    return dict(position=eye,rotationXYZW=rot,fov=fov,ev=8)
def candidates(tag):
    out=scratch(tag)
    cams=read(lab/'fit1/poses.json')
    cams['match']=read(lab/'fit2/poses.json')['cafe']
    cams['flowers']=cams.pop('ground')
    cams['scooter']=aim([-10.8,1.55,3.78],[-7.4,1.26,.6],39)
    cams['table']=aim([7.7,2.1,9.4],[4.8,1.4,7.0],43)
    cams['paving']=aim([-16,1.62,-1.5],[-12.7,.35,-5.5],52)
    cams['frontage']=aim([-15.1,2.05,.55],[-1.67,3.27,.8],57)
    cams['gateway']=aim([-9.6,2.14,12.24],[-3.6,4.8,7.9],58)
    cams['courtyard']=aim([-30.58,2.6,-12.12],[-14,5.6,-6.23],58)
    cams['lane']=aim([23.,3.4,19.5],[7,3.4,13.93],53)
    cams['roof']=aim([-8.,14.4,22.2],[3.5,3.4,7.4],57)
    write(out/'poses.json',cams)
if __name__=='__main__':candidates(sys.argv[1])
