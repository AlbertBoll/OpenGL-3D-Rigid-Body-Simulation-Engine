"""G1 only. One local panorama and sparse, first-return sky observations.

No surface charts are solved here. All energy is evaluated under the selected
rig. The analytic Point is the sole owner of the reflected light itself.
"""
from PIL import Image
from support import *

SITE_RAYS=2048
SPACING=1.
RADIUS=5.35
SUN_DIRECTIONS=4
SKY_DIRECTIONS=40

def diffuse_bases(g,face,bc):
    """Sample actual source base-color and metal maps at primary barycentrics."""
    table=bindings()
    scene,idx,attr=extracted()
    draws=g.draws(face)
    result=np.empty((len(face),3),dtype='f')
    groups=defaultdict(list)
    order=np.argsort(draws)
    indices,begins=np.unique(draws[order],return_index=True)
    for j,i in enumerate(indices):
        groups[g.rows[i]['mat']].append((g.rows[i],order[begins[j]:begins[j+1] if j+1<len(indices) else None]))
    for name,rows in groups.items():
        ids=np.concatenate([sel for _,sel in rows])
        if name in FINISH:
            color,metal,rough=FINISH[name]
            result[ids]=np.array(color)*(.96*(1-metal))
            continue
        m=table[name]
        coord=[]
        for r,sel in rows:
            q=scene['primitives'][r['source']['primitive']]
            tri=idx[face[sel]-r['begin']+q['index']]+q['vertex']
            weights=np.column_stack([1-bc[sel].sum(1),bc[sel]])
            coord.append(np.einsum('ni,nij->nj',weights,attr[tri,6:8]))
        uv=np.vstack(coord)
        def lookup(path,metal=False):
            with Image.open(ROOT/path) as image:
                w,h=image.size
                u,v=np.floor((uv*[1,-1]%1)*[w,h]).astype(int).T
                a=np.asarray(image)[v%h,u%w]
                check(a.ndim==2 and a.shape[1]>=3 and a.dtype==np.uint8,('Texture source',path,image.mode))
                if metal:return a[:,2:3]/255.
                a=a[:,:3]/255.
                return np.where(a<.04045,a/12.92,((a+.055)/1.055)**2.4)
        color=lookup(m['color']) if m.get('color') else np.ones((1,3))
        metal=m['metal']*(lookup(m['scalar'],True) if m['metal'] and m.get('scalar') else 1.)
        color=np.minimum(m['limit'],color*m['gain']*np.array(m.get('base',[1,1,1])))
        f=((m['ior']-1)/(m['ior']+1))**2
        result[ids]=color*((1.-f)*(1.-m['thin']))*(1-metal)
    check(np.isfinite(result).all() and result.min()>=0,'Diffuse source')
    return result

def radiance(g,world,architecture,origins,dirs):
    """Single finite hit, then visible incident light. No lamp emission in this sum."""
    recipe=setup()
    sky=np.array(recipe['sky'])*recipe['dome']
    sun=np.array(recipe['beamColor'])*recipe['beam']
    toward=unit(np.array(recipe['toward']))
    f,t,bc=world.cast(origins,dirs)
    ok=f>=0
    hit=f[ok]
    d=dirs[ok]
    p=(origins[ok]+d*t[ok,None]).astype('f')
    tri=g.xyz[hit]
    n=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))
    n*=np.where((n*d).sum(1,keepdims=True)>0,-1.,1.).astype('f')
    albedo=diffuse_bases(g,hit,bc[ok])
    points=np.zeros_like(albedo)
    # Architecture-only direct visibility has the same blocker set as GERV0004.
    for r in g.rig:
        q=r['light']
        delta=np.array(r['position'],'f')-p
        dist=np.linalg.norm(delta,axis=1)
        cosine=np.sum(delta*n,axis=1)/np.maximum(dist,1.e-7)
        mask=(cosine>0)&(dist>1.e-4)&(dist<q['range'])
        if not mask.any():continue
        s=dist[mask]
        blocked=architecture.cast(r['position'],-delta[mask]/s[:,None],s-.0003)[0]>=0
        fade=np.clip((1.-s/q['range'])/(1.-q['attenuation']['fadeStartFraction']),0.,1.)**2
        e=(~blocked)*q['intensity']*80.*cosine[mask]*fade/s
        points[mask]+=e[:,None]*q['color']
    def incident(directions):
        energy=np.zeros(len(hit),dtype='f')
        for l in directions:
            cos=np.sum(n*l,axis=1)
            mask=cos>0.
            f=world.cast(p[mask]+n[mask]*.0003,l)[0]
            energy[mask]+=(f<0)*cos[mask]
        return energy[:,None]/len(directions)
    side=unit(np.cross([0.,0.,1.],toward))
    a=2*np.pi*(np.arange(SUN_DIRECTIONS)+.25)/SUN_DIRECTIONS
    disc=(np.cos(a[:,None])*side+np.sin(a[:,None])*np.cross(toward,side))
    rays=unit(toward+.7071068*np.tan(np.deg2rad(.5*recipe['diameter']))*disc)
    moon=incident(rays.astype('f'))*sun
    dome=incident(sphere(SKY_DIRECTIONS).astype('f'))*sky*(4*np.pi)
    rgb=np.empty_like(dirs,dtype='f')
    rgb[ok]=(points+dome+moon)*albedo/np.pi
    rgb[~ok]=sky
    check(np.isfinite(rgb).all() and rgb.min()>=0,'Local radiance')
    return rgb,ok,dict(finite=int(ok.sum()),sky=int((~ok).sum()),peak=float(rgb.max()),mean=rgb.mean(0),
            finitePoint=(points*albedo/np.pi).mean(0),finiteSun=(moon*albedo/np.pi).mean(0),
            finiteSky=(dome*albedo/np.pi).mean(0))

def sh9(d):
    x,y,z=d.T
    return np.column_stack((np.full(len(x),.28209479),.48860251*y,.48860251*z,.48860251*x,
          1.09254843*x*y,1.09254843*y*z,.31539157*(3*z*z-1),1.09254843*x*z,.54627422*(x*x-y*y)))

def locations(world):
    candidates=[]
    for x in [-12.75,-9.84,-5.91,-1.85,2.16,6.16,10.04,12.87]:
        for y in [1.12,3.07,6.42,8.14,11.53]:
            for z in ([-1.34,1.34] if y>10 else [-4.72,-1.34,1.34,4.72]):
                candidates.append([x,y,z])
    candidates+= [[15.,1.33,0.],[16.5,2.33,0.]]
    pts=np.array(candidates,'f')
    distances=world.cast(pts[:,None],sphere(96),8)[1]
    keep=(distances.min(1)>.25)&(np.median(distances,axis=1)>1.05)
    check(50<keep.sum()<=146,'Probe positions')
    return pts[keep],pts[~keep]

def sectors(g,world,pts):
    # GEIRF003: 6 faces, 8x8 patches per face. Estimate local support from
    # actual hits. Retain the receiver-side plane on coherent planar patches.
    t=np.arange(8)
    y,x=np.meshgrid(t,t,indexing='ij')
    v,u=np.meshgrid(np.arange(3),np.arange(3),indexing='ij')
    grid=np.column_stack((x.ravel(),y.ravel()))[:,None,:]
    jitter=np.column_stack((u.ravel(),v.ravel()))
    uv=(grid+(jitter+.5)/3)*.25-1
    faces=[]
    for a in range(3):
        for sign in (1,-1):
            q=np.zeros((64,9,3))
            q[:,:,a]=sign
            q[:,:,(a+1)%3]=uv[:,:,0]
            q[:,:,(a+2)%3]=uv[:,:,1]
            faces.append(q)
    dirs=np.concatenate(faces).astype('f')
    scale=np.linalg.norm(dirs,axis=2)
    face,t,_=world.cast(pts[:,None,None,:],dirs/scale[:,:,None],RADIUS)
    z=t/scale
    tri=g.xyz[face[:,:,4]]
    normal=unit(np.cross(tri[:,:,1]-tri[:,:,0],tri[:,:,2]-tri[:,:,0]))
    center=z[:,:,4,None]*dirs[None,:,4,:]
    along=(center*normal).sum(-1)
    normal*=np.where(along<0,-1.,1.)[:,:,None]
    offset=np.abs(along)
    est=z*np.einsum('nki,kji->nkj',normal,dirs)
    plane=(abs(est-offset[:,:,None])<.018).sum(-1)>=6
    valid=plane&(face[:,:,4]>=0)&(offset>.025)
    hull=np.zeros((len(pts),384,4),dtype='<f4')
    hull[valid,:3]=normal[valid]/(offset[valid,None]+.007)
    hull[:,:,3]=np.where(valid,RADIUS,z.max(-1)+.008)
    return hull,float(valid.mean())

def field(out,pts,coeff,hull):
    lo=np.array([-17.,-2.,-10.])
    dims=(38,22,21)
    z,y,x=np.mgrid[:dims[2],:dims[1],:dims[0]]
    centers=lo+SPACING*(np.column_stack((x.ravel(),y.ravel(),z.ravel()))+.5)
    distances=np.linalg.norm(centers[:,None,:]-pts[None,:,:],axis=-1)
    near=np.argsort(distances,axis=1)[:,:12].astype('<u2')
    near[np.take_along_axis(distances,near,axis=1)>RADIUS+SPACING*.86603]=65535
    data=bytearray(struct.pack('<8sII4I5f3I',b'GEIRF003',0,0,*dims,len(pts),*lo,SPACING,.001,0,0,0))
    data.extend(near.tobytes())
    for p,c,h in zip(pts,coeff,hull,strict=True):
        data.extend(struct.pack('<4f',*p,RADIUS))
        data.extend(np.append(c,0.).astype('<f2').tobytes())
        data.extend(h.astype('<f4').tobytes())
    check(len(data)==64+len(near)*24+6216*len(pts) and np.isfinite(coeff.astype('f2')).all()
          and np.isfinite(hull).all(),'Probe buffer layout')
    put(out/'Preview.geirr',data)
    return digest(data)

def panorama_blob(rgb):
    h,w=rgb.shape[:2]
    exponent=np.frexp(rgb.max(2))[1].astype('i')
    code=np.zeros((h,w,4),'u1')
    code[:,:,:3]=np.clip(np.rint(rgb*np.exp2(8.-exponent[:,:,None])),0,255).astype('u1')
    code[:,:,3]=np.where(rgb.max(2)>1.e-22,exponent+128,0)
    code[code[:,:,3]==0]=0
    header=f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {h} +X {w}\n'
    buf=bytearray(header.encode())
    for scanline in code:
        buf.extend([2,2,w//256,w%256])
        for lane in scanline.T:
            for i in range(0,w,128):
                chunk=lane[i:i+128]
                buf.append(len(chunk))
                buf.extend(chunk.tobytes())
    return buf

def browser_card(rgb):
    # Match the project's linear panorama thumbnail transfer and BMP layout.
    h,w=rgb.shape[:2]
    x=((np.arange(384)+.5)*w/384).astype(int)
    y=((np.arange(192)+.5)*h/192).astype(int)
    a=rgb[y[::-1,None],x,::-1]
    a=a/(1+a)
    raw=np.rint(255*np.where(a<=.0031308,12.92*a,1.055*a**(1/2.4)-.055)).astype('u1').tobytes()
    return struct.pack('<2sI4xIIiiHHII16x',b'BM',54+len(raw),54,40,384,192,1,24,0,len(raw))+raw

def sample(out,rig):
    g=Geometry(rig)
    start=time.perf_counter()
    with World(g.xyz) as world:
        pts,removed=locations(world)
        hull,fraction=sectors(g,world,pts)
        print('Probes',len(pts),'planar support',fraction,flush=True)
        dirs=sphere(SITE_RAYS).astype('f')
        w,h=1024,512
        rays=np.concatenate((np.tile(dirs,(len(pts),1)),panorama(w,h).reshape(-1,3))).astype('f')
        origins=np.vstack((np.repeat(pts,SITE_RAYS,0),np.broadcast_to(ORIGIN,(w*h,3))))
        with World(g.xyz[:g.static]) as architecture:
            rgb,hits,energy=radiance(g,world,architecture,origins,rays)
    signal=rgb[:-w*h].reshape(len(pts),SITE_RAYS,3)
    # E/pi: Lambert convolution in the engine's real SH order.
    convolution=np.array([1]+[2/3]*3+[.25]*5)
    coeff=np.einsum('nk,pnc->pkc',sh9(dirs),signal)*(4*np.pi/SITE_RAYS)*convolution[None,:,None]
    field_hash=field(out,pts,coeff,hull)
    local=rgb[-w*h:].reshape(h,w,3)
    data=panorama_blob(local)
    put(out/'Court.hdr',data)
    put(out/'Court.bmp',browser_card(local))
    put(out/'capture.json',dict(key=g.key,rig=digest(json.dumps(rig).encode()),sites=pts,rejected=removed,
        skyDirections=SKY_DIRECTIONS,moonDirections=SUN_DIRECTIONS,sectorPlaneFraction=fraction,
        directionsPerProbe=SITE_RAYS,firstHitSamples=len(rgb),energy=energy,
        field=field_hash,environment=digest(data),seconds=time.perf_counter()-start,
        meanRadiance=signal.mean(1),skyFraction=1-hits[:-w*h].reshape(len(pts),-1).mean(1)))
    print('Radiance',energy,'time',time.perf_counter()-start,'s')

if __name__=='__main__':
    sample(fresh(sys.argv[1]),read(WORK/sys.argv[2]/'fixtures.json')['configs']['C'])
