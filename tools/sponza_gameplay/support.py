"""Build keyed GERV depth support. All coordinates are world-space metres."""
from geometry import *

ORIGIN=np.array([0.,1.56,0.],dtype='f')
def octahedral(a,b):
    y=1.-abs(a)-abs(b)
    u=np.where(y<0,(1.-abs(b))*np.where(a<0,-1.,1.),a)
    v=np.where(y<0,(1.-abs(a))*np.where(b<0,-1.,1.),b)
    return unit(np.stack([u,y,v],axis=-1))

def panorama(w,h,reverse=False):
    x=np.pi*((np.arange(w)+.5)*2/w-1)
    t=np.pi*((np.arange(h)+.5)/h-.5)*(1 if reverse else -1)
    return np.stack((np.outer(np.cos(t),np.cos(x)),np.outer(np.sin(t),np.ones(w)),
                     np.outer(np.cos(t),np.sin(x))),axis=-1)

def encode(depth,z):
    check(np.isfinite(depth).all() and depth.min()>=0 and z>0,'Depth range')
    return np.rint((depth.astype(float)/z).clip(0,1)*65535).astype('<u2')

def build(geo,out,n):
    check(512<=n<=1024 and 0<len(geo.rig)<=32,'Depth geometry')
    start=time.perf_counter()
    center=(geo.lo+geo.hi)*.5
    half=(geo.hi-geo.lo)*.5+.01
    reach=float(np.linalg.norm(half*2)+np.linalg.norm(ORIGIN-center)+.1)
    coords=(np.arange(n)+.5)*2/n-1
    layers=[]
    with World(geo.xyz) as world:
        axes=list(np.eye(3))+list(-np.eye(3))
        axes+=[unit(np.array([1 if bits&(1<<k) else -1 for k in range(3)])) for bits in range(8)]
        for d in axes:
            up=[0.,0.,1.] if abs(d[1])>.9 else [0.,1.,0.]
            u=unit(np.cross(up,d))
            v=np.cross(d,u)
            sx,sy,z=np.abs(np.array([u,v,d]))@half
            eye=center+z*d+np.outer(coords,u*sx)[None,:,:]+np.outer(coords,v*sy)[:,None,:]
            _,dist,_=world.cast(eye,-d,2*z,0.)
            layers.append(encode(dist,2*z))
        _,dist,_=world.cast(ORIGIN,panorama(n,n,True),reach)
        layers.append(encode(dist,reach))
    print('Exterior and parallax',round(time.perf_counter()-start,2),'seconds',flush=True)
    # Pairing excludes the fixture draw set only from local transport.
    # It remains in the moon, visible geometry and radial reflection depth.
    with World(geo.xyz[:geo.static]) as world:
        directions=octahedral(*np.meshgrid(coords,coords)).astype('f')
        records=[]
        for r in geo.rig:
            value=np.array([*r['position'],r['light']['range']],'<f4')
            _,dist,_=world.cast(value[:3],directions,value[3])
            layers.append(encode(dist,value[3]))
            records.append(value)
    t=np.stack(layers)
    check(t.shape==(len(records)+15,n,n) and np.all(t.min((1,2))<65535),'Empty shadow or reflection depth layer')
    payload=struct.pack('<8sII10f',b'GERV0004',n,len(layers),*center,*half,*ORIGIN,reach)+bytes.fromhex(geo.key)
    payload+=t.tobytes()+np.stack(records).astype('<f4').tobytes()
    put(out/'Night.gerv',payload)
    put(out/'depth.json',dict(key=geo.key,rays=t.size,geometry=geo.n,opaqueDraws=len(geo.rows),architectural=geo.static,
           origins=records,panorama=ORIGIN,center=center,half=half,reach=reach,images=n,depthBytes=t.nbytes,
           hitFractions=(t<65535).mean((1,2)),sha256=digest(payload),seconds=time.perf_counter()-start))
    print('Depth',t.nbytes,'bytes',round(time.perf_counter()-start,2),'seconds',flush=True)

def visibility(stored,L,d,r,cos):
    # Independent CPU equivalent of the shader's four R16 comparisons.
    n=stored.shape[0]
    v=-L/np.abs(L).sum(-1,keepdims=True)
    uv=v[:,[0,2]]
    uv=np.where(v[:,1,None]<0,(1-abs(uv[:,::-1]))*np.where(uv<0,-1.,1.),uv)
    texel=(.5+.5*uv)*n-.5
    base=np.floor(texel).astype(int)
    f=texel-base
    bias=2./65535+(d/r)*(1.+4.*np.sqrt(np.maximum(0,1.-cos*cos))/np.maximum(.16,abs(cos)))/n
    value=np.zeros(len(d))
    for x,y in [(0,0),(0,1),(1,0),(1,1)]:
        ix,iy=(base+[x,y]).clip(0,n-1).T
        value+=(d/r-bias<=stored[iy,ix]/65535.)*np.abs((1-x)-f[:,0])*np.abs((1-y)-f[:,1])
    return value

if __name__=='__main__':
    rig=read(WORK/sys.argv[2]/'fixtures.json')['configs']['C']
    build(Geometry(rig),fresh(sys.argv[1]),1024)
