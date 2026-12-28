"""Camera-independent coverage of the central court and both enclosed galleries."""
from evidence import G2, G2SCENE, W, g, read, put, sha, pin
from trace import World
import numpy as np

GEOMETRY = G2/'dgeo'
X = np.linspace(-10.6,10.6,13)
Y = np.array([.76,3.35])
Z = np.array([-4.98,-1.75,0.,1.75,4.98])
GRID = np.array([[x,y,z] for y in Y for z in Z for x in X],np.float32)
PLAN = W/'placement.json'


def world_data():
    meta=read(GEOMETRY/'meta.json')
    path=GEOMETRY/'world.f32'
    pin(path,meta['world'])
    triangles=np.memmap(path,'<f4','r').reshape(-1,3,3)
    assert len(triangles)==meta['total']==5208620
    return triangles,meta['rows']


def opaque(triangles,rows):
    return triangles[np.repeat([r['opaque'] for r in rows],[r['count'] for r in rows])]


def paving():
    q=G2/'query02'
    source=read(q/'record.json')
    for k in ['query','pixels']:
        pin(q/(k+'.bin'),source[k])
    pixels=np.memmap(q/'pixels.bin','<f4','r').reshape(-1,3)
    hits=np.memmap(q/'query.bin','<u4','r').reshape(-1,3)
    l,t,r,b=read(G2/'arcade01/crop.json')['bounds']
    i,x,y=pixels.T
    which=(i==source['labels'].index('Silk Arcade'))&(x>=l)&(x<r)&(y>=t)&(y<b)
    triangles,rows=world_data()
    lane=hits[which,0]//2
    uv=hits[which,1:].view('f')
    row=np.searchsorted(np.cumsum([r['count'] for r in rows]),lane,side='right')
    assert len(lane)==520 and all(rows[k]['material']=='floor_01' for k in row)
    xyz=triangles[lane].astype(float)
    points=np.einsum('ni,nij->nj',np.c_[1-uv.sum(1),uv],xyz)
    prior=read(G2/'arcade01/packed.json')
    assert np.allclose([points.min(0),points.max(0)],[prior['minimum'],prior['maximum']],atol=1e-6)
    return points


def main():
    g.room(4.21)
    triangles,rows=world_data()
    points=paving()
    with World(opaque(triangles,rows)) as world:
        distance=world.cast(GRID[:,None],g.sphere(4096),40)[1]
        clearance=distance.min(1)
        assert clearance.min()>.36 and np.median(distance,1).min()>1.15
        # Reconstruct the actual paving sample and test both bracketing x origins.
        base=np.clip(np.searchsorted(X,points[:,0])-1,0,len(X)-2)
        origins=GRID[len(X)*4+base[:,None]+np.arange(2)]
        delta=points[:,None,:]-origins
        ranges=np.linalg.norm(delta,axis=-1)
        hits=world.cast(origins,g.unit(delta),ranges-.00025)[0]
        assert (hits<0).all()
        # A long horizontal lane and its neighbouring court lane are separated
        # by opaque columns and cloth. Keep the blocked pairs as negative controls.
        opposite=GRID[len(X)*2+base[:,None]+np.arange(2)]
        delta=points[:,None,:]-opposite
        blocked=world.cast(opposite,g.unit(delta),np.linalg.norm(delta,axis=-1)-.00025)[0]>=0
    cubeBytes=len(GRID)*6*8*sum((32>>i)**2 for i in range(6))
    maskBytes=2*3*17*4*sum((64>>i)**2 for i in range(7))
    combined=257006500+cubeBytes+maskBytes
    assert combined<256<<20
    plan=dict(grid=GRID,x=X,y=Y,z=Z,cubeBytes=cubeBytes,maskBudget=maskBytes,
              projectedCombined=combined,clearance=clearance,minimum=float(clearance.min()),
              medianRange=np.median(distance,1),arcade=dict(samples=len(points),support=int((hits<0).sum()),
              minDistance=float(ranges.min()),maxDistance=float(ranges.max()),blockedAcross=int(blocked.sum())),
              source=sha(G2SCENE),geometry=sha(GEOMETRY/'meta.json'),resolution=[256,128],samples=64)
    put(PLAN,plan)
    print('Bounds',plan['minimum'],plan['arcade'],'bytes',combined,flush=True)


if __name__=='__main__':
    main()
