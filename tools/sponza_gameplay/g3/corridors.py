"""Prove a convex empty volume from a pane to a horizontal receiver rectangle."""
from placement import world_data, World, g, G2, W, put,sha,read
from apertures import records,GLASS
from evidence import GAME
from pathlib import Path
import numpy as np


def survey():
    t,rows=world_data()
    rig,fixtures=records()
    proof={}
    eyes={e['name']:np.array(e['transform']['position']) for e in read(GAME)['entities'] if 'camera' in e}
    ids=np.repeat(np.arange(len(rows)),[r['count'] for r in rows])
    opaque=np.array([r['opaque'] for r in rows])[ids]
    lo=t.min(1).astype(float)
    hi=t.max(1).astype(float)
    for i,f in enumerate(fixtures):
        if f['style']!=1:continue
        r=rig[i]
        number=i+1
        c=np.array(r['position'])
        pts=np.array(r['geometry'][GLASS]).reshape(-1,3)
        own=np.array([row['entity']==f'Votive lantern {number:02d}' for row in rows])[ids]
        assert own.any() and np.all(opaque[own])
        # Limit the hull before the stone dais, the central hatch and
        # adjacent lower lanterns. The reach follows the local spacing.
        x=min(abs(o['position'][0]-c[0]) for j,o in enumerate(rig)
              if j!=i and o['position'][2]*c[2]>0 and fixtures[j]['style']==1)
        dx=float(np.float32(min(.49*x,11.-abs(c[0]))))
        dz=float(np.float32(np.copysign(.25,c[2])-c[2]))
        rect=np.array([[c[0]-dx,0,min(c[2],c[2]+dz)],[c[0]+dx,0,max(c[2],c[2]+dz)]])
        bounds=np.vstack([np.minimum(rect[0],pts.min(0)),np.maximum(rect[1],pts.max(0))])
        # Test every opaque triangle AABB, not just a set of sampled paths.
        # Coplanar contact at y=0 is a receiver. The aperture includes its
        # own posts, foot and caps. All other overlaps deny the extension.
        lower=bounds[0]-.0001
        lower[1]=.000001
        conflict=opaque&~own&np.all(hi>=lower,axis=1)&np.all(lo<=bounds[1]+.0001,axis=1)
        blockers=np.unique(ids[conflict])
        registration={}
        for name,eye in eyes.items():
            xz=(eye*c[1]+c*eye[1])/(eye[1]+c[1])
            xz[1]=0
            registration[name]=dict(specular=xz,distance=np.linalg.norm(c-xz),
                inside=bool(np.all((rect[0]<=xz)&(xz<=rect[1]))))
        proof[str(i)]=dict(lamp=number,center=c,rect=rect,hull=bounds,run=[dx,dz],
            hits=int(conflict.sum()),materials=[rows[k]['entity'] for k in blockers],
            admitted=not conflict.any(),range=r['light']['range'],cameras=registration)
        print(number,dx,dz,int(conflict.sum()),registration['Grazing paving'])
    indices=[i for i,v in proof.items() if v['admitted']]
    assert 0<len(indices)<=8
    for i in indices:
        a=proof[i]['rect']
        for j in indices:
            if i==j:continue
            b=proof[j]['rect']
            assert np.any(a[0]>b[1]) or np.any(a[1]<b[0])
    for i in ('25','26'):
        v=proof[i]
        p=v['cameras']['Grazing paving']
        assert v['admitted'] and p['inside'] and p['distance']>v['range']
    put(W/'corridors.json',dict(script=sha(Path(__file__)),world=sha(G2/'dgeo/meta.json'),
        panes=sha(W/'mask01/measure.json'),geometryTriangles=len(t),accepted=indices,proof=proof))


if __name__=='__main__':survey()
