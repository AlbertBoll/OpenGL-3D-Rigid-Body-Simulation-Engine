"""Request extra sites at high-frequency contacts, independent of any camera or light ID."""
from geometry import *
import struct
def choose(tag,threshold=.20,steps=8,edge=.06):
    out=scratch(tag)
    threshold=float(threshold);steps=int(steps)
    a=np.memmap(lab/'surveyNear/support.bin','<u4','r').reshape(-1,8)
    g=np.memmap(lab/'guide/guides.bin','<f4','r').reshape(-1,10)[a[:,2]]
    d=np.memmap(lab/'density/spacing.bin','<f4','r')[a[:,2]]
    contrast,nearest,mean,peak=a[:,4:].view('f').T
    length,height,gain,q,low,covered=g[:,:6].T
    # Allocate additional sites where proximity changes quickly and the
    # primary spacing is coarse relative to a contact. Favor contacts on
    # otherwise open surfaces. An unselected cell retains the complete solve.
    sampling=contrast*np.sqrt(np.minimum(q*1000,2))/(1+nearest/.04)
    sampling*=np.minimum(1,d/.04)*np.minimum(1,height/.32)*np.minimum(1,length/.48)/(1+8*covered)
    edge=float(edge)
    # Continue the refined area into adjacent cells with measured variation
    # so the transition to the primary field falls away from the contact.
    ids=sampling>=threshold
    if edge>0:
        codes=(a[:,0].astype('i8')<<32)+a[:,3]
        seeds=codes[ids]
        for dk in [-1,1,-65536,65536,-65535,65535,-65537,65537]:
            target=seeds+dk
            where=np.minimum(np.searchsorted(codes,target),len(codes)-1)
            ids[where[(codes[where]==target)&(sampling[where]>=edge)]]=True
    faces=a[ids,:4].copy()
    assert len(faces)>0 and np.isfinite(sampling).all()
    keys=(faces[:,0].astype('i8')<<32)+faces[:,3]
    assert np.all(np.diff(keys)>0)
    neighbors=np.zeros(len(faces),'<u4')
    for bit,(x,y) in enumerate([(-1,0),(1,0),(0,-1),(0,1),(-1,-1),(1,-1),(-1,1),(1,1)]):
        seek=keys+x+(y<<16)
        at=np.minimum(np.searchsorted(keys,seek),len(keys)-1)
        neighbors|=(keys[at]==seek).astype('<u4')<<bit
    with (out/'extra.bin').open('xb') as f:
        f.write(struct.pack('<If',steps,.064))
        np.c_[faces,neighbors].astype('<u4').tofile(f)
    source=['density/spacing.bin','surveyNear/support.bin','guide/guides.bin','mesh/triangles.bin']
    report=dict(criterion=threshold,edge=edge,tiles=len(faces),faces=len(np.unique(faces[:,2])),width=.064,steps=steps,
                extraSites=len(faces)*(steps+1)**2,sources={k:sha(lab/k) for k in source},sha=sha(out/'extra.bin'))
    print(report)
    write(out/'selection.json',report)
if __name__=='__main__':choose(*sys.argv[1:])
