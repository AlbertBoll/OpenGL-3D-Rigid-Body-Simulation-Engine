"""Assemble the oriented receiver support. Draw layout, never a cited view, determines coverage."""
import sys,struct,csv,time
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'docs/pre_editor/static_lighting_visibility'))
import common
W=ROOT/'logs/pre_editor/cinematic-day'
common.L=W
from sheets import data,unpack,sha,write,read,np
geo=W/'dgeo'
meta=read(geo/'meta.json')
N=meta['total']

def plan(out,sites,**kw):
    dest=out/'sites.npy'
    assert sites.dtype==np.float32 and sites.shape[1]==6 and np.isfinite(sites).all()
    assert np.allclose(np.linalg.norm(sites[:,3:],axis=1),1,atol=.00001)
    np.save(dest,sites)
    p=dict(geometry=meta['world'],count=len(sites),sites=sha(dest),**kw)
    write(out/'plan.json',p)
    print(out.name,p,flush=True)

def opened(k):
    path=W/(k+'support')
    a=np.loadtxt(path/'summary.csv',skiprows=1,delimiter=',')[:,:5].astype(int)
    c=np.loadtxt(W/(k+'cert/cert.csv'),skiprows=1,delimiter=',')
    assert np.array_equal(a[:,0],c[:,0]) and np.all(c[:,[9,10,11,13,14]]==0)
    return a,np.memmap(path/'sites.bin','<f4','r').reshape(-1,9),np.memmap(path/'faces.bin','<i4','r').reshape(-1,3)

def owners(out,k):
    if k in ('p','f'):
        blob,q=data('d')
        desc,s,faces=opened(k)
        with (out/'owners.bin').open('xb') as f:
            for i,start,count,first,n in desc:
                if not count:continue
                ids,_=unpack(blob,q[i])
                f.write(struct.pack('<II',count,len(ids)))
                f.write(ids[:,0].tobytes())
        source=s[:,2:8]
    else:
        rows=np.memmap(W/k/'roots.bin','<u4','r').reshape(-1,5)
        source=np.memmap(W/k/'sites.bin','<f4','r').reshape(-1,6)
        assert rows[:,2].sum()==len(source)
        with (out/'owners.bin').open('xb') as f:
            for i in range(0,len(rows),131072):
                seg=rows[i:i+131072]
                use=seg[seg[:,2]>0]
                b=np.ones((len(use),3),'<u4')
                b[:,0]=use[:,2]
                b[:,2]=use[:,0]>>1
                b.tofile(f)
    plan(out,source,source=k,owners=sha(out/'owners.bin'))

def panels(out):
    blob,q=data('d')
    lanes=np.full(2*N,-1,'<i4')
    labels=[];points=[];positions=[];indices=[];levels=[]
    v=f=0
    area=0.
    proofs={}
    for k in ['p','f']:
        desc,s,faces=opened(k)
        dest=W/(k+'volume')
        totals=next(csv.DictReader((dest/'totals.csv').open()))
        assert int(totals['violations'])==0
        proofs[k]=totals
        area+=float(totals['relocated'])
        step=np.fromfile(dest/'states.bin','u1').reshape(-1,2)[:,1]
        use=np.fromfile(dest/'used.bin','u1').astype(bool)
        assert len(step)==len(faces) and len(use)==len(s)
        lifts=np.fromfile(W/(k+'lift1/risk.bin'),'<u4').reshape(-1,8)
        final=s[:,2:8].copy()
        final[lifts[:,0],:3]=lifts[:,5:].view('<f4')
        written=np.zeros(len(use),bool)
        for i,start,count,first,n in desc:
            ok=step[first:first+n]<6
            if not np.any(ok):continue
            tri=faces[first:first+n][ok]
            a,ix=np.unique(tri.ravel(),return_inverse=True)
            assert start<=a.min() and a.max()<start+count and ok.sum()<=65535 and len(a)<=65535
            r=q[i]
            ids,_=unpack(blob,r)
            addr=2*ids[:,0]+int(r[4])
            assert (lanes[addr]==-1).all()
            lanes[addr]=len(labels)
            written[a]=True
            labels.append((i,v,len(a),f,int(ok.sum())))
            positions.append(s[a,:2])
            points.append(final[a])
            indices.append(ix.reshape(-1,3).astype('<u4')+v)
            levels.append(step[first:first+n][ok])
            v+=len(a)
            f+=ok.sum()
        assert np.array_equal(written,use)
    np.save(out/'panels.npy',np.array(labels,'<u4'))
    np.save(out/'lanes.npy',lanes)
    np.save(out/'faces.npy',np.vstack(indices))
    np.save(out/'guards.npy',np.concatenate(levels))
    np.save(out/'uv.npy',np.vstack(positions))
    plan(out,np.vstack(points),proof=proofs,area=area,triangles=int(f),panels=len(labels),lanes=int((lanes>=0).sum()))

def residual(out,base):
    tri=np.memmap(geo/'world.f32','<f4','r').reshape(-1,3,3)
    index=np.load(W/base/'lanes.npy',mmap_mode='r')
    assert len(tri)==N and len(index)==2*N
    area=0.;n=zero=0;lost=0.
    with (out/'risk.bin').open('xb') as f:
        for r in meta['rows']:
            begin,end=r['start'],r['start']+r['count']
            x=tri[begin:end].astype(float)
            a=.5*np.linalg.norm(np.cross(x[:,1]-x[:,0],x[:,2]-x[:,0]),axis=1)
            y=x-np.roll(x,1,axis=1)
            span=np.linalg.norm(y,axis=2).max(1)
            lanes=np.arange(2*begin,2*end,1 if r['two'] else 2,dtype='<u4')
            lanes=lanes[index[lanes]<0]
            keep=a[(lanes>>1)-begin]>1.e-11
            zero+=int((~keep).sum())
            lost+=float(a[(lanes[~keep]>>1)-begin].sum())
            lanes=lanes[keep]
            at=(lanes>>1)-begin
            data=np.zeros((len(lanes),5),'<u4')
            data[:,0]=lanes
            data[:,3].view('f')[:]=a[at]
            data[:,4].view('f')[:]=span[at]
            f.write(data.tobytes())
            n+=len(lanes)
            area+=float(a[at].sum())
    report=dict(area=area,entries=n,subTolerance=zero,tinyArea=lost,source=sha(W/base/'plan.json'),mask=sha(out/'risk.bin'))
    write(out/'risk.json',report)
    print(report,flush=True)

if __name__=='__main__':
    out=Path(sys.argv[1])
    dict(owners=owners,panels=panels,residual=residual)[sys.argv[2]](out,*sys.argv[3:])
