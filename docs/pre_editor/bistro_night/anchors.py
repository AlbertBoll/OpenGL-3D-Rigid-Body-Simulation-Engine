"""World-space suspension and intersection checks. No scene edits."""
from geometry import *
from scipy.spatial.transform import Rotation as R
from rig import targets
def near_candidates(points):
    # Collect triangles around the full spans before testing exact intersections.
    ids=[]
    for at in range(0,len(tri),40000):
        t=tri[at:at+40000,:,:3]
        select=((t.max(1)>=points.min(0)-2)&(t.min(1)<=points.max(0)+2)).all(1)
        ids.append(np.flatnonzero(select)+at)
    ix=np.concatenate(ids)
    per_mesh=np.array([r['mat'] for r in mesh['rows']])
    ix=ix[per_mesh[np.searchsorted([r['first'] for r in mesh['rows']],ix,side='right')-1]>6]
    return ix,tri[ix,:,:3].astype(float)
def intersections(candidate,point,d):
    ix,t=candidate
    edge1=t[:,1]-t[:,0]
    edge2=t[:,2]-t[:,0]
    h=np.cross(d,edge2)
    s=point-t[:,0]
    p=np.cross(s,edge1)
    dot=lambda a,b:np.sum(a*b,axis=1)
    with np.errstate(divide='ignore',invalid='ignore'):
        det=dot(edge1,h)
        u=dot(s,h)/det
        v=dot(p,d)/det
        distance=dot(p,edge2)/det
        picks=np.flatnonzero((u>=0)&(v>=0)&(u+v<=1)&(np.abs(distance)<2))
    rows=[r['first'] for r in mesh['rows']]
    hits=[]
    for j in sorted(picks,key=lambda j:abs(distance[j])):
        row=mesh['rows'][int(np.searchsorted(rows,ix[j],side='right'))-1]
        hits.append(dict(m=names[row['mat']],t=distance[j],pt=point+distance[j]*d,face=int(ix[j])))
    return hits
def run(out):
    all_rigs={}
    rig=read(lab/'rig/rig.json')
    for label in targets:
        row=rig[label]
        base=np.asarray(row['anchors'])
        moved=np.asarray(row['diagnosticEnds'])
        candidate=near_candidates(np.r_[base,moved])
        record={}
        for name,ends in [('current',base),('diagnostic',moved)]:
            span=ends[0]-ends[1]
            u=span/np.linalg.norm(span)
            hits=[intersections(candidate,q,sgn*u) for q,sgn in zip(ends,(1,-1))]
            record[name]=hits
            print(label[-2:],name,[(len(h),[(x['m'],round(x['t'],3)) for x in h[:4]]) for h in hits])
        all_rigs[label]=record
    write(out/'anchors.json',all_rigs)
if __name__=='__main__':run(scratch(sys.argv[1]))
