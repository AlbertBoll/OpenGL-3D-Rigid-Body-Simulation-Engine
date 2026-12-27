"""Geometry-only bridge into the original grid and true-face stencil builders."""
from surface import *
import shutil

def volume(out,k):
    src=W/(k+'volume')
    for name in ['used.bin','states.bin','totals.csv']:
        shutil.copyfile(src/name,out/name)
    assert not int(next(csv.DictReader((out/'totals.csv').open()))['violations'])
    shutil.copyfile(W/(k+'lift1/risk.bin'),out/'risk.bin')

def directory(n,idx):
    mask=np.zeros(((n+15)//16,2),'<u4')
    assert idx[0]>=0 and idx[-1]<2*n and np.all(idx[1:]>idx[:-1])
    count=np.bincount(idx>>5,minlength=len(mask))
    mask[:,1]=16+mask.size+count.cumsum()-count
    np.bitwise_or.at(mask[:,0],idx>>5,np.uint32(1)<<(idx&31))
    return mask

def layout(out,src,pitch):
    src=W/src
    _,q=data('d')
    panels=np.load(src/'panels.npy')
    lookup=np.load(src/'lanes.npy')
    lanes=np.flatnonzero(lookup>=0).astype('<u4')
    mask=directory(N,lanes)
    uv=np.load(src/'uv.npy')
    faces=np.load(src/'faces.npy')
    level=np.load(src/'guards.npy')
    assert len(faces)==len(level) and np.max(level)<6 and np.max(faces)<len(uv)
    faces[:,0]|=level.astype('<u4')<<29
    records=np.zeros((len(panels),16),'<u4')
    start=16+mask.size+len(lanes)
    a=start+records.size
    b=a+uv.size
    end=b+faces.size
    # The reindexer consumes positions, guards and faces. Coefficients
    # are supplied separately after solving, never read from this file.
    hdr=np.array([0x31564c53,1,end,N,0,len(meta['rows']),0,len(uv),len(faces),
                  a,b,b,end,len(lanes),len(panels),1],'<u4')
    ptr=start+lookup[lanes].astype('<u4')*16
    pitch=float(pitch)
    r=q[panels[:,0]]
    records[:,:3].view('<f4')[:]=r[:,7:10]
    records[:,3:9].view('<f4')[:]=r[:,13:19]
    records[:,9:11]=np.maximum(1,np.ceil(r[:,-2:]*pitch))
    records.view('<f4')[:,11]=pitch
    records[:,13]=panels[:,0]
    records[:,14]=b+panels[:,3]*3
    records[:,15]=panels[:,4]
    panels[:,1:3].tofile(out/'sizes.bin')
    with (out/'mesh.bin').open('xb') as f:
        for w in [hdr,mask,ptr,records,uv,faces]:f.write(w.tobytes())
        assert f.tell()==end*4
    write(out/'layout.json',dict(header=hdr,source=sha(src/'plan.json'),mesh=sha(out/'mesh.bin'),sizes=sha(out/'sizes.bin')))
    print(hdr)
if __name__=='__main__':
    dict(volume=volume,layout=layout)[sys.argv[2]](Path(sys.argv[1]),*sys.argv[3:])
