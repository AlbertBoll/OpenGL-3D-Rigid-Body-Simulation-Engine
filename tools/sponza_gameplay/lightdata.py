"""Close the sparse preview against the actual scene. No per-surface solve."""
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree
from fieldcheck import *

def connected_slots(world,centers,pts,dist,index,step):
    # The runtime tests a plane or depth per sector. Exclude probe/cell
    # pairs with no line of sight into the cell. Prefer probes with an
    # unobstructed line to the centre, then its interior corners.
    ii,jj=np.where(dist<=RADIUS+step*.8661)
    through=np.zeros_like(index,dtype=np.uint8)
    corner=step*.49*np.array(np.meshgrid(*[(-1,1)]*3)).reshape(3,-1).T
    offsets=np.vstack((np.zeros(3),corner))
    for begin in range(0,len(ii),24000):
        a=ii[begin:begin+24000]
        b=jj[begin:begin+24000]
        p=pts[index[a,b]]
        ray=centers[a,None]+offsets-p[:,None]
        clear=world.cast(p[:,None],unit(ray),np.linalg.norm(ray,axis=-1))[0]<0
        through[a,b]=clear.sum(1)+8*clear[:,0]
    return through

def grid_records(obs,pts,hull,coeff,world):
    # Centre a cell on the floor. Keep the first ring of paving observations
    # below the cross-vault boundary. The last four are visibility fallback
    # only, never added to an already supported sample.
    step=.5
    origin=step*np.array([-34.5,-4.5,-20.5])
    dims=(76,44,43)
    z,y,x=np.mgrid[:dims[2],:dims[1],:dims[0]]
    centers=origin+step*(np.column_stack((x.ravel(),y.ravel(),z.ravel()))+.5)
    dist,index=cKDTree(pts).query(centers,12)
    score=connected_slots(world,centers,pts,dist,index,step)
    def prioritized(vis,idx,d):
        # Pack both groups independently. A sentinel terminates its group.
        i=np.argsort(np.where(vis>0,d+RADIUS*(vis<=8),np.inf),axis=1)
        return np.take_along_axis(np.where(vis>0,idx,65535),i,axis=1)
    # Require either a clear centre or a majority of clear corners for
    # the primary set. Retain partial visibility only as a fallback.
    candidate=np.full_like(index,65535)
    candidate[:,:8]=prioritized(np.where(score>=5,score,0),index,dist)[:,:8]
    candidate[:,8:]=prioritized(np.where(score<5,score,0),index,dist)[:,:4]
    ring=np.flatnonzero(pts[:,1]<1.5)
    band=abs(centers[:,1])<.25
    counts=band.sum()
    low,order=cKDTree(pts[ring]).query(centers[band],8)
    # The widest clear paving bay is 4.06 x 3.38 metres at 1.12 m
    # vertical separation. Taper from the corner to the next bay.
    limit=math.sqrt(2.03**2+1.69**2+1.12**2)/math.sqrt(.75)
    indices=np.full((counts,12),65535,dtype='<u2')
    fallback=score[band].copy()
    fallback[(pts[index[band],1]<1.5)&(dist[band]<limit-step*.8661)]=0
    indices[:,8:]=prioritized(fallback,index[band],dist[band])[:,:4]
    eligible=low<=limit+step*.8661
    indices[:,:8][eligible]=(order+len(pts))[eligible]
    candidate[band]=indices
    grid=candidate.astype('<u2').reshape(*dims[::-1],12)
    packed=np.r_[np.arange(len(pts)),ring]
    radius=np.r_[np.full(len(pts),RADIUS),np.full(len(ring),limit)]
    check(np.isfinite(coeff).all() and (grid[grid!=65535]<len(packed)).all(),'Sparse lookup indices')
    data=bytearray(struct.pack('<8sII4I5f3I',b'GEIRF003',0,0,*dims,len(packed),*origin,step,.001,0,0,0))
    data.extend(grid.tobytes())
    for i,r in zip(packed,radius,strict=True):
        data.extend(struct.pack('<4f',*pts[i],r))
        data.extend(np.append(coeff[i],0.).astype('<f2').tobytes())
        data.extend(hull[i].astype('<f4').tobytes())
    check(len(data)==64+grid.nbytes+6216*len(packed),'Irradiance extent')
    put(obs/'Preview.geirr',data)
    return dict(field=digest(data),lowerRadius=limit,grid=dims,step=step,lowerAliases=len(ring),records=len(packed))

def build(out,rig,capture,cycles):
    doc=read(capture/'capture.json')
    g=Geometry(rig)
    first=parse(capture/'Preview.geirr')
    inp=read(cycles/'job.json')['pins']
    check(read(cycles/'cost.json')['code']==0 and sha(WORK/'rooms/fixtures.json')==inp[str(WORK/'rooms/fixtures.json')],'Job input')
    check(g.key==doc['key']==read(cycles/'rooms.json')['key'],'Stale geometry')
    check(np.array_equal(first['p'],doc['sites']),'Probe membership')
    coeff=np.load(cycles/'sh.npy')
    local=np.load(cycles/'panorama.npy')
    check(local.shape==(512,1024,3) and coeff.shape==(len(first['p']),9,3),'Capture dimensions')
    pts=first['p']
    with World(g.xyz) as world:
        anchors=np.vstack((pts,ORIGIN))
        delta=anchors[None]-anchors[:,None]
        visible=world.cast(anchors[:,None],unit(delta),np.linalg.norm(delta,axis=-1))[0]<0
        n,labels=connected_components(visible&visible.T,directed=False)
        keep=labels[:-1]==labels[-1]
        rays=panorama(1024,512)
        miss=world.cast(ORIGIN,rays)[0]<0
        sky=np.array(setup()['sky'])*setup()['dome']
        clear=(np.abs(local-sky).max(-1)<.01)
        check(clear[miss].mean()>.95 and clear[~miss].mean()<.001,'Panorama orientation')
        meta=grid_records(out,pts[keep],first['hull'][keep],coeff[keep],world)
    hdr=panorama_blob(local)
    put(out/'Court.hdr',hdr)
    put(out/'Court.bmp',browser_card(local))
    meta.update(key=g.key,rig=doc['rig'],environment=digest(hdr),sites=pts[keep],discarded=pts[~keep],
          components=n,skyRecall=clear[miss].mean(),falseSky=clear[~miss].mean(),
          paths=read(cycles/'rooms.json')['total'],observations=len(pts),
          source={p.name:sha(p) for p in (cycles/'sh.npy',cycles/'panorama.npy',capture/'Preview.geirr')})
    put(out/'capture.json',meta)
    print('Reachable',keep.sum(),'of',len(pts),'radius',meta['lowerRadius'],'sky recall',meta['skyRecall'])

if __name__=='__main__':
    label,rig,capture,cycles=sys.argv[1:]
    build(fresh(label),read(WORK/rig/'fixtures.json')['configs']['C'],WORK/capture,WORK/cycles)
