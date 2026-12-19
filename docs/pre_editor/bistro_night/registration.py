"""Rigid pinhole registration. Fixed physical landmarks only. No image transformation."""
from geometry import *
from scipy.optimize import least_squares
pairs=[
# Input is the original 1920x1080 Cycles image, target is ORCA's 1200x675.
(641,739,403,459),(1215,730,761,459),(643,891,406,554),(1200,890,751,556),
(807,662,505,412),(1035,663,649,412),(447,924,277,577),
(351,806,220,504),(1543,761,962,478),(730,447,459,282),
(1073,450,672,284),(800,543,502,346),(904,555,566,347),
(736,680,457,425),(1104,677,692,424),(962,772,600,480),
(501,413,313,258),(826,841,514,526),(906,853,565,530),
(736,375,461,235),(1188,297,744,184),(562,283,350,178)]
def register():
    initial=read(lab/'layout/poses.json')['cafe']
    f=540/np.tan(np.deg2rad(initial['fov']/2))
    origin=np.asarray(initial['position'])
    p=np.asarray(pairs,float)
    direction=np.stack((p[:,0]-960,540-p[:,1],np.full(len(p),-f)),axis=1)@Rotation.from_quat(initial['rotationXYZW']).as_matrix().T
    t=np.full(len(p),np.inf)
    for i in range(0,len(tri),100000):
        v=tri[i:i+100000,:,:3]
        e1=v[:,1]-v[:,0];e2=v[:,2]-v[:,0]
        g=np.cross(e1,e2)
        d=v[:,0]-origin
        h=np.einsum('ij,ij->i',d,g)
        subset=h<0
        h=h[subset]
        a=g[subset]@direction.T
        b=np.cross(e2[subset],d[subset])@direction.T
        c=np.cross(d[subset],e1[subset])@direction.T
        with np.errstate(divide='ignore',invalid='ignore'):
            t=np.minimum(t,np.where((b<=0)&(c<=0)&(b+c>=a)&(a<0),h[:,None]/a,np.inf).min(0))
    assert np.isfinite(t).all()
    world=origin+t[:,None]*direction
    lamps=read(lab/'survey/emit.json')
    markers={86:(182,130),90:(1003,137),94:(335,283),95:(249,279),96:(752,277),99:(791,268),
             44:(68,144),15:(1101,133),16:(152,169),135:(350,177),137:(282,183),139:(743,185)}
    pts=np.concatenate([world,[lamps[i]['center'] for i in markers]])
    goal=np.concatenate([p[:,2:],list(markers.values())])
    def pose(a):
        return dict(position=a[:3],rotationXYZW=Rotation.from_euler('YX',a[3:5],degrees=True).as_quat(),fov=a[5],ev=8)
    result=least_squares(lambda a:(proj(pts,pose(a))-goal).ravel(),[-16,5.2,2,-80,-10,59],loss='soft_l1')
    camera=pose(result.x)
    err=lambda c:np.linalg.norm(proj(pts,c)-goal,axis=1)
    out=scratch(sys.argv[1])
    write(out/'fit.json',dict(pairs=p,markers=markers,points=pts,goal=goal,before=err(initial),after=err(camera)))
    print(result.x,err(initial).round(1),err(camera).round(1))
    print('median',np.median(err(initial)),np.median(err(camera)))
    other=next(e for e in read(day)['entities'] if e['name']=='ORCA terrace')
    def aim(xyz,yaw,pitch,fov=52):
        return dict(position=xyz,rotationXYZW=Rotation.from_euler('YX',[yaw,pitch],degrees=True).as_quat(),fov=fov,ev=8)
    poses=dict(cafe=camera,terrace=dict(position=other['transform']['position'],rotationXYZW=other['transform']['rotationXYZW'],fov=other['camera']['verticalFovDegrees'],ev=8),
               masonry=aim([-13,6.5,.2],-106,9,46),arch=aim([-14,3,3.4],-125,4),street=aim([-13.1,3,-2.5],-40,3),
               glazing=aim([9.48,2.24,10.34],15,-4,37.64),ground=aim([9.48,2.24,10.34],83,8,37.64))
    write(out/'poses.json',poses)
if __name__=='__main__':register()
