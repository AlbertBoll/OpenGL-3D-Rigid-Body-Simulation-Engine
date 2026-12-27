"""Independent facet support for non-coplanar tessellation.
The same rule applies to any input draw. No reuse of a neighbouring plane.
"""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from mesh import *
import mesh
def build(scene,tag,k,rate,contact):
    t=time.perf_counter()
    m,tri,lookup=source(k+'Geo')
    assert m['scene']==scene
    blob,q=data(k)
    n,c,a,size,g,fill=geometry(q)
    eligible=(n==1)&(a>=.012)&(fill>=.25)&(fill<1.001)&(q[:,5]==0)
    out=output(tag,450<<20)
    # Derive boundary subdivisions from actual edge lengths. Long edges get
    # at least 24 divisions at coarse scale. Use the same positions across
    # opposite orientations without requiring equal area on both sides.
    def divideEdges(s,spacing,start,cut):
        if cut or not len(s):return divide(s,spacing,start,cut)
        h=np.maximum(np.linalg.norm(s[:,1]-s[:,0],axis=1)/24.,max(contact,1./(1.6*rate)))
        return divide(s,h,start,cut)
    mesh.divide=divideEdges
    records=[];fail=[]
    with (out/'mesh.bin').open('xb') as f:
        for j,i in enumerate(np.flatnonzero(eligible)):
            if j%2048==0:
                print(j,int(i),'time',round(time.perf_counter()-t,2),flush=True)
                room(150<<20)
            r=q[i]
            rows,cuts=unpack(blob,r)
            # Resolve small structures at the panel pitch. On broad facets
            # use a minimum of 5 interior and 16 contact divisions per root
            # area. An obstruction still causes independent sectors on a cut.
            scale=np.sqrt(a[i])
            localRate=min(rate,5./scale)
            step=max(contact,scale/16.)
            try:
                p,faces,blocked=layout(tri[lookup[rows[:,0]]],rows,cuts,r,localRate,step,True)
            except (ValueError,RuntimeError,OverflowError) as err:
                fail.append([i,str(err)])
                continue
            records.append([i,len(p),len(faces),len(blocked)])
            f.write(struct.pack('<4I',*records[-1]))
            for x in (p,faces,blocked):f.write(x.tobytes())
    np.save(out/'index.npy',np.asarray(records,'i'))
    totals=np.sum(records,axis=0)
    rec=dict(geo=k+'Geo',style='perimeterFacets',rate=rate,contact=contact,epsilon=eps,all=len(q),
             eligible=eligible.sum(),sheets=len(records),area=a[np.array(records)[:,0]].sum(),faces=totals[2],vertices=totals[1],
             constrained=totals[3],failures=fail,seconds=time.perf_counter()-t,domainHash=sha(L/(k+'Domains')/'patches.bin'),
             mesh=sha(out/'mesh.bin'),source=sha(D/'facets.py'),layout=sha(D/'mesh.py'))
    write(out/'rec.json',rec)
    print('summary',{k:v for k,v in rec.items() if k!='failures'},'failed',len(fail),flush=True)
if __name__=='__main__':build(*sys.argv[-5:-2],*map(float,sys.argv[-2:]))
