"""Angular coverage of the actual milk glass after the gilt and bronze first-hit test."""
from evidence import G1, G2, GAME, W, SHOW, g, sha, read, put, digest, pin
from placement import PLAN
from fixtures import rotation, BRONZE, GLASS, GOLD
from trace import World
import numpy as np
import sys

SHAPES=(7,26)
TILTS=17
ROTATIONS=3
SIZE=64
SPAN=6.
SAMPLES=4


def geometry(r):
    # Derive the physical radius and the first spoke angle from the same mesh
    # used to produce the opaque project pieces. Use common scale only after
    # checking the window, all posts, foot and lower hardware.
    local={k:(np.array(v)-r['position'])@rotation(r['index']) for k,v in r['geometry'].items()}
    radius=np.linalg.norm(local[GLASS][...,[0,2]],axis=-1).max()
    theta=np.arctan2(rotation(r['index'])[0,2],rotation(r['index'])[0,0])
    return {k:v/radius for k,v in local.items()},float(radius),float(theta)


def records():
    src=G1/'rig/fixtures.json'
    pin(src,read(G2/'package02/package.json')['rig'])
    rig=read(src)['configs']['C']
    assert len(rig)==29
    lights=[e for e in read(GAME)['entities'] if e.get('light',{}).get('kind')=='Point']
    assert len(lights)==len(rig)
    poses={e['id']:e['transform'] for e in read(GAME)['entities']}
    gerv=SHOW/read(GAME)['view']['reflectionVisibility']['uri'][10:]
    with gerv.open('rb') as f:
        f.seek(-len(lights)*16,2)
        slots=np.frombuffer(f.read(),'<f4').reshape(-1,4)
    rows=[]
    for i,rec in enumerate(rig):
        parts,radius,yaw=geometry(rec)
        style=int(rec['role']=='votive')
        exemplar=geometry(rig[SHAPES[style]])[0]
        for name,v in parts.items():
            ref=exemplar[name]
            # The ceiling rod length is independent of the aperture. Only
            # the section reaching the ceiling differs between hanging units.
            if name==BRONZE and not style:
                v=v[v[:,:,1].max(1)<2.]
                ref=ref[ref[:,:,1].max(1)<2.]
            assert np.allclose(v,ref,atol=.00005),(name,i)
        member=SHOW/f'Assets/Materials/Sponza Night Gameplay/Milk glass {i+1:02}.gematerial'
        emission=read(member)['emissive']
        assert np.allclose(emission,rec['emission'])
        light,=[e for e in lights if e['name']==f'Point {i+1:02}']
        assert np.array_equal(slots[i],np.array([*poses[light['parent']]['position'],light['light']['range']],dtype='f'))
        assert np.allclose(light['light']['color'],rec['light']['color']) and not light['light']['castShadows']
        rows.append(dict(style=style,radius=radius,yaw=yaw,emission=emission,id=light['id']))
    return rig,rows


def render(parts):
    # Width = 6 radii in the plane through the source centre. Each channel
    # samples a different inverse distance. Orthographic is the far limit.
    n=SIZE*SAMPLES
    v,u=np.mgrid[:n,:n]
    u,v=[((a.ravel()+.5)/n-.5)*SPAN for a in (u,v)]
    output=[]
    tri=np.vstack([parts[k] for k in (GLASS,BRONZE,GOLD)])
    with World(tri) as world:
        for el in np.linspace(-np.pi*.5,np.pi*.5,TILTS):
            for az in np.linspace(0.,np.pi/8,ROTATIONS):
                forward=np.array([np.cos(az)*np.cos(el),np.sin(el),np.sin(az)*np.cos(el)])
                right=np.array([-np.sin(az),0.,np.cos(az)])
                up=np.cross(right,forward)
                points=u[:,None]*right+v[:,None]*up
                bands=[]
                for inv in np.arange(4)/7.5:
                    eye=-forward/(inv if inv else .001)
                    direction=g.unit(forward+points*inv)
                    origin=eye if inv else points-64*forward
                    face=world.cast(origin,direction,128)[0]
                    exposed=(face>=0)&(face<len(parts[GLASS]))
                    bands.append(exposed.reshape(SIZE,SAMPLES,SIZE,SAMPLES).mean((1,3)))
                output.append(np.stack(bands,-1))
    return np.stack(output).astype('f')


def kernels(mask):
    # Positive planar GGX kernel for the projected footprint. Zero beyond the
    # image. No renormalization of a partial source or lifting hidden areas.
    levels=[mask]
    p=np.arange(SIZE)+.5
    for level in range(1,7):
        n=SIZE>>level
        width=1<<level
        c=(np.arange(n)+.5)*width
        q=(c[:,None]-p[None,:])**2
        squared=(q[:,None,:,None]+q[None,:,None,:]).reshape(n*n,SIZE*SIZE)
        weight=(width**2/np.pi/(squared+width**2)**2).astype('f')
        filtered=weight@mask.transpose(1,2,0,3).reshape(SIZE*SIZE,-1)
        levels.append(filtered.reshape(n,n,len(mask),4).transpose(2,0,1,3))
    return levels


def main(label):
    assert label.startswith('mask') and label.isalnum()
    g.room(3.6)
    rig,rows=records()
    raw=np.concatenate([render(geometry(rig[i])[0]) for i in SHAPES])
    levels=kernels(raw)
    data=b''.join(np.rint(255*image).astype('u1').tobytes() for image in levels)
    assert 0<=min(float(a.min()) for a in levels)<=max(float(a.max()) for a in levels)<=1.001
    assert len(data)==read(PLAN)['maskBudget']
    summary=[]
    for mask in raw.reshape(2,TILTS,ROTATIONS,SIZE,SIZE,4):
        central=mask[TILTS//2,0]
        count=int((central[32,:,0]>.5).sum())
        topBottom=mask[[0,-1],:,:,:,0].sum((1,2,3))
        summary.append(dict(sideCount=count,nearCenter=central[32,:,3],farCenter=central[32,:,0],
                            endWindows=topBottom,area=mask.mean((2,3))*SPAN**2))
        print('Resolved side',count,'end visibility',topBottom,'centre',central[32,20:44,0])
        assert count>8 and np.max(topBottom)<1.
    put(W/label/'window.bin',data)
    put(W/label/'measure.json',dict(source=sha(G1/'rig/fixtures.json'),script=sha(__import__('pathlib').Path(__file__)),
            shapes=SHAPES,bytes=len(data),sha=digest(data),rows=rows,profiles=summary))


if __name__=='__main__':
    main(sys.argv[1])
