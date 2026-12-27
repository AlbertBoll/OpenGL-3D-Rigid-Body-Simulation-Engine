"""Cut each independent support plane with actual cross sections, then triangulate.
Executed by Blender for its constrained Delaunay implementation. No Cycles calls.
"""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from sheets import *
from charts import source
from mathutils.geometry import delaunay_2d_cdt
eps=1.2e-5
def clip(s,span):
    if not len(s):return s
    p=s[:,0];d=s[:,1]-p
    d=np.where(abs(d)<1e-14,1.e-14,d)
    a,b=(-eps-p)/d,(span+eps-p)/d
    lo=np.minimum(a,b).max(1).clip(0,1)
    hi=np.maximum(a,b).min(1).clip(0,1)
    m=(hi-lo)*np.linalg.norm(d,axis=1)>eps
    return p[m,None,:]+np.stack([lo[m],hi[m]],1)[:,:,None]*d[m,None,:]
def divide(s,spacing,start,cut):
    if not len(s):return np.zeros((0,2)),np.zeros((0,2),'i'),np.zeros((0,2))
    d=s[:,1]-s[:,0]
    size=np.linalg.norm(d,axis=1)
    n=np.maximum(1,np.ceil(size/spacing).astype('i'))
    indices=np.repeat(np.arange(len(s)),n+1)
    j=np.arange(len(indices))
    i=j-np.repeat(np.cumsum(n+1)-n-1,n+1)
    v=s[indices,0]+d[indices]*(i/n[indices])[:,None]
    j=j[i<n[indices]]+start
    if cut:
        # Insert a second row along long contact segments on both sides.
        # This locates falloff separately from the value on the cut.
        k=(size[indices]>spacing)&(i>0)&(i<n[indices])
        delta=d[indices[k]][:,::-1]*np.array([-1,1])*(.45*spacing/size[indices[k]])[:,None]
        extra=np.vstack([v[k]-delta,v[k]+delta])
    else:extra=np.zeros((0,2))
    return v,np.column_stack([j,j+1]),extra
def layout(xyz,rows,s,r,rate,contact,perimeter=False):
    o=r[7:10]
    frame=r[13:19].reshape(2,3)
    span=r[-2:]
    xy=(xyz-o)@frame.T
    if r[4]:xy=xy[:,::-1].copy()
    if not (np.isfinite(xy).all() and (xy>=-1e-5).all() and (xy<span+1e-5).all()):raise ValueError('coordinates')
    # Keep actual face constraints including concave perimeters and holes.
    v=xy.reshape(-1,2)
    orig=np.arange(len(v)).reshape(-1,3)
    seam=clip(s,span)
    cutv,edge,extra=divide(seam,contact,len(v),True)
    w=xy[:,::-1] if r[4] else xy
    side,corner=np.nonzero(rows[:,1,None] & np.array([1,2,4]))
    boundary=np.stack([w[side,corner],w[side,(corner+1)%3]],axis=1)
    bv,border,_=divide(boundary,max(contact,1./(1.6*rate)),len(v)+len(cutv),False)
    # Interior equilateral lattice. Higher linear rate only close to cuts.
    nx,ny=np.maximum(1,np.ceil(span*rate/[1.,.8660254]).astype(int))
    u,t=np.meshgrid(np.arange(nx),np.arange(ny))
    inside=np.column_stack([((u+.5+((t%2)*2-1)*.19)*span[0]/nx).ravel(),((t+.5)*span[1]/ny).ravel()])
    extra=extra[((extra>=0)&(extra<=span)).all(1)]
    # Origin-local coordinates avoid losing precision in a large scene.
    coords=np.vstack([v,cutv,bv,inside,extra])
    # A GPU primitive boundary is not automatically a radiance boundary.
    # Only constrain the true perimeter and the section of each obstacle.
    # Leave edge IDs for cuts first and mark only those as separators.
    lines=np.vstack([edge,border]) if perimeter else edge
    footprints=[] if perimeter else orig.tolist()
    pts,edges,fs,_,edge_orig,face_orig=delaunay_2d_cdt(coords.tolist(),lines.tolist(),footprints,0,eps,True)
    if not fs:raise ValueError('empty')
    if any(len(f)!=3 for f in fs):raise ValueError('nontriangle')
    # The CDT face provenance is unreliable where a constraint coincides
    # with a footprint edge. Classify disjoint triangle interiors in double
    # precision against the original faces, including the holes, instead.
    p=np.array(pts,dtype='f')
    faces=np.asarray(fs,dtype='i')
    area=p[faces].astype(float)
    d=area[:,1:]-area[:,:1]
    a=.5*(d[:,0,0]*d[:,1,1]-d[:,1,0]*d[:,0,1])
    if a.min() < -2.e-9:raise ValueError('inversion')
    sample=area.mean(1)
    valid=np.zeros(len(a),bool)
    for x,y,z in xy:
        if len(xy)>6:
            lo=np.minimum(np.minimum(x,y),z)
            hi=np.maximum(np.maximum(x,y),z)
            j=np.flatnonzero((sample[:,0]>=lo[0])&(sample[:,1]>=lo[1])&(sample[:,0]<=hi[0])&(sample[:,1]<=hi[1]))
        else:j=slice(None)
        if not isinstance(j,slice) and not len(j):continue
        test=sample[j]
        def positive(pt,b):
            return (b[0]-pt[0])*(test[:,1]-pt[1])>=(b[1]-pt[1])*(test[:,0]-pt[0])
        valid[j]|=positive(x,y)&positive(y,z)&positive(z,x)
    keep=valid&(a>1.e-11)
    faces=faces[keep]
    if not len(faces):raise ValueError('empty-domain')
    if abs(a[keep].sum()-r[6])>max(.000002, .0002*r[6]):raise ValueError('area')
    mask=np.array([any(i<len(edge) for i in x) for x in edge_orig])
    blocked=np.asarray(edges,dtype='i')[mask]
    return p,faces,blocked
def process(scene,tag,k,style,rate,contact):
    t=time.perf_counter()
    m,tri,lookup=source(k+'Geo')
    assert m['scene']==scene
    blob,q=data(k)
    n,c,a,size,g,fill=geometry(q)
    # The first campaign targets panels, vault facets and structural trim, independently
    # of orientation, name, project units in the source file or existing chart breaks.
    eligible=(n>=2)&(a>=.012)&(fill>=.25)&(fill<1.001)&(q[:,5]==0)
    if style=='structure':
        eligible &= ((a>=.08)|(size.min(1)>.067))&(np.abs(g[:,1])<.01)
    elif style=='architecture':
        eligible &= (np.abs(g[:,1])<.01)|(abs(g[:,1])>.9999)
    elif style=='perimeter':
        pass
    elif style=='perimeterAligned':
        eligible &= (np.abs(g[:,1])<.01)|(abs(g[:,1])>.9999)
    elif style=='details':
        eligible &= ~((np.abs(g[:,1])<.01)|(abs(g[:,1])>.9999))
    elif style=='ground':
        eligible &= abs(g[:,1])>.9999
    elif style=='trial':
        eligible &= (np.arange(len(n))%17==0)
    else:assert style=='all'
    out=output(tag,400<<20)
    records=[];fail=[]
    with (out/'mesh.bin').open('xb') as f:
        for j,i in enumerate(np.flatnonzero(eligible)):
            r=q[i]
            if j%500==0:
                print(j,int(i),'vertices',sum(x[1] for x in records),'time',round(time.perf_counter()-t,2),flush=True)
                room(100<<20)
            rows,cuts=unpack(blob,r)
            try:
                p,faces,blocked=layout(tri[lookup[rows[:,0]]],rows,cuts,r,rate,contact,style.startswith('perimeter'))
            except (ValueError,RuntimeError,OverflowError) as err:
                fail.append([i,str(err)])
                continue
            records.append([i,len(p),len(faces),len(blocked)])
            f.write(struct.pack('<4I',*records[-1]))
            for x in (p,faces,blocked):f.write(x.tobytes())
    np.save(out/'index.npy',np.asarray(records,'i'))
    totals=np.sum(records,axis=0)
    rec=dict(geo=k+'Geo',style=style,rate=rate,contact=contact,epsilon=eps,all=len(q),
             eligible=eligible.sum(),sheets=len(records),area=a[np.array(records)[:,0]].sum(),faces=totals[2],vertices=totals[1],constrained=totals[3],
             failures=fail,seconds=time.perf_counter()-t,domainHash=sha(L/(k+'Domains')/'patches.bin'),mesh=sha(out/'mesh.bin'))
    write(out/'rec.json',rec)
    print('summary',{k:v for k,v in rec.items() if k!='failures'},'failed',len(fail),flush=True)
if __name__=='__main__':
    scene,tag,k,style,rate,contact=sys.argv[-6:]
    process(scene,tag,k,style,float(rate),float(contact))
