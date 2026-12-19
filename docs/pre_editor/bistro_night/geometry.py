from paths import *
import numpy as np
from scipy.spatial.transform import Rotation
from scipy.sparse.csgraph import connected_components
from scipy.sparse import coo_matrix
mesh=read(lab/'mesh/mesh.json')
tri=np.memmap(lab/'mesh/triangles.bin','<f4','r',shape=(mesh['count'],3,8))
materials=[read(assets/k[10:]) for k in mesh['mats']]
names=[Path(k).stem for k in mesh['mats']]
def parts(ids):
    pts=tri[ids,:,:3].copy()
    _,q=np.unique(np.rint(pts.reshape(-1,3)*10000).astype('i'),axis=0,return_inverse=True)
    count,ind=connected_components(coo_matrix((np.ones(q.size),(q,np.roll(q.reshape(-1,3),1,1).ravel())),shape=(q.max()+1,)*2),directed=False)
    group=ind[q.reshape(-1,3)[:,0]]
    order=np.argsort(group)
    for i in np.split(order,np.cumsum(np.bincount(group))[:-1]):
        yield ids[i]
def proj(p,camera):
    t=(np.asarray(p)-camera['position'])@Rotation.from_quat(camera['rotationXYZW']).as_matrix()
    return [600,337.5]-337.5*t[...,:2]*[1,-1]/(t[...,2:3]*np.tan(np.deg2rad(camera['fov']/2)))
def survey(out):
    components=[]
    area=[]
    for i,m in enumerate(materials):
        rows=[r for r in mesh['rows'] if r['mat']==i]
        ids=np.concatenate([np.arange(r['first'],r['first']+r['count']) for r in rows])
        p=tri[ids,:,:3]
        a=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0])
        area.append([names[i],len(a),float(.5*np.linalg.norm(a,axis=1).sum()),m['kind'],m.get('doubleSided')])
        if any(m['emissive']):
            for indices in parts(ids):
                p=tri[indices,:,:3]
                a=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0])
                mn,mx=p.min((0,1)),p.max((0,1))
                components.append(dict(mat=i,name=names[i],indices=indices,center=(mn+mx)*.5,size=mx-mn,area=np.linalg.norm(a,axis=1).sum()*.5))
    s=sorted(area,key=lambda x:-x[2])
    print(len(components),'area',sum(v[2] for v in area),s[:12])
    write(out/'emit.json',components)
    write(out/'area.json',s)
    for j,c in enumerate(components):
        if np.linalg.norm(c['center']-[-12,5,0])<12:print(j,c['name'].replace('Paris_StringLights_01_','')[:11],c['center'].round(3),c['size'].round(2),round(c['area'],4))
if __name__=='__main__':survey(scratch(sys.argv[1]))
