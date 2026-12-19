"""Check whether an original keyed pose explains the different strand locations."""
from fixtures import *
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation as R
targets={
    'StringLight_Wind_22':{35:(207,34),11:(343,132),53:(390,156),26:(415,159),57:(430,153)},
    'StringLight_Wind_21':{59:(701,165),28:(761,172),55:(845,173),13:(966,164),36:(1165,136)}}
def project(c,pts):return proj(pts,c)
def angles(out):
    cam=read(lab/'fit2/poses.json')['cafe']
    version,obs,edges=parse()
    lookup={o.props[0]:o for o in obs}
    linked=defaultdict(list)
    for c in edges:
        if c.props[1] in lookup:linked[c.props[2]].append((lookup[c.props[1]],c.props[3:]))
    doc=read(day)
    bulbs=read(lab/'survey/emit.json')
    results={}
    for label,goals in targets.items():
        item=next(e for e in doc['entities'] if e['name']==label)
        identity=next(o for o in obs if o.id==b'Model' and name(o)==label)
        f=item['transform'];origin=np.array(f['position'])*.016
        rot=R.from_quat(f['rotationXYZW'])
        position=np.array([bulbs[i]['center'] for i in goals])
        want=np.array(list(goals.values()))
        wires=next(row for row in mesh['rows'] if row['owner']==item['id'] and row['mat']==0)
        points=tri[wires['first']:wires['first']+wires['count'],:,:3].reshape(-1,3)
        v=np.linalg.svd(points-points.mean(0),full_matrices=False)[2][0]
        if v[0]>0:v=-v
        fwd=points@v
        ends=np.array([points[fwd.argmin()],points[fwd.argmax()]])
        curves={}
        for node,key in linked[identity.props[0]]:
            if node.id!=b'AnimationCurveNode' or key!=[b'Lcl Rotation']:continue
            for curve,channel in linked[node.props[0]]:
                if curve.id!=b'AnimationCurve':continue
                time=np.array(get(curve,b'KeyTime').props[0])/46186158000
                keys=np.array(get(curve,b'KeyValueFloat').props[0])
                curves[channel[0][-1:]]=time,keys
        samples=np.unique(np.concatenate([x[0] for x in curves.values()]))
        frames=np.stack([np.interp(samples,*curves[axis]) for axis in [b'X',b'Y',b'Z']],axis=1)
        def dist(points):return np.linalg.norm(points-want,axis=-1)
        def angleframe(q):return project(cam,R.from_euler('xyz',q,degrees=True).apply(rot.inv().apply(position-origin))+origin)
        estimates=np.stack([angleframe(q) for q in frames])
        best=dist(estimates).mean(1).argmin()
        def pose(a,xyz):
            return origin+a[:3]+R.from_rotvec(a[3:]).apply(xyz-origin)
        def fit(par):
            rendered=project(cam,pose(par,position))
            # Preserve the span between buildings. Penalize moving an
            # anchor 10 cm as much as 1 image pixel in this diagnostic.
            return np.r_[(rendered-want).ravel(),(pose(par,ends)-ends).ravel()*10]
        a=least_squares(fit,np.zeros(6),bounds=([-1,-1.5,-1,-.5,-.5,-.5],[1,1.5,1,.5,.5,.5])).x
        start=project(cam,position)
        moved=pose(a,ends)
        results[label]=dict(original=start,measured=want,anchors=ends,keys=len(samples),
                bestKey=float(samples[best]),projected=estimates[best],bestError=dist(estimates[best]),
                baseError=dist(start),diagnosticPose=a,diagnosticEnds=moved,diagnosticDelta=dist(project(cam,pose(a,position))),
                hypotheticalPixels=project(cam,pose(a,position)),span=np.linalg.norm(ends[0]-ends[1]))
        print(label,'base',dist(start).round(1),'best keyed',dist(estimates[best]).round(1),
            'pose',a.round(3),'anchors delta', (moved-ends).round(3),'residual',dist(project(cam,pose(a,position))).round(2))
    write(out/'rig.json',results)
if __name__=='__main__':angles(scratch(sys.argv[1]))
