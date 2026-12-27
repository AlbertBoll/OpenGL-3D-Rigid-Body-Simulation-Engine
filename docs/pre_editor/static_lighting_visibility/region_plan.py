"""Build and audit a supplemental partition over geometry-screened primitive sides."""
from risk_summary import *
import subprocess
def run(program,study,pitch,name):
    r=load(study)
    where=L/study
    m=read(where/'report.json')
    key=m['geo']
    geometry=L/key
    info=read(geometry/'meta.json')
    f=geometry/'world.f32'
    assert info['world']==m['geometry']==sha(f)
    tool=read(L/program/'recipe.json')
    exe=L/program/'regions.exe'
    assert tool['code']=='regions' and sha(exe)==tool['exe']
    dest=output(name,600<<20)
    source=where/'risk.bin'
    with (dest/'input.txt').open('x') as inp:
        print(info['total'],info['mapped'],len(info['rows']),file=inp)
        for row in info['rows']:
            print(row['start'],row['count'],row['gelm'],1,int(row['two']),file=inp)
    args=[str(exe),str(f),str(source),pitch]
    t=time.monotonic()
    with (dest/'build.log').open('xb') as log:
        rc=subprocess.call(args,cwd=dest,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
    write(dest/'report.json',dict(command=args,tool=tool,seconds=time.monotonic()-t,exit=rc,
             study=study,geo=key,geometry=info['world'],maskEnvelope=True,source=sha(source),input=sha(dest/'input.txt')))
    print(rc,(dest/'build.log').read_text()[-700:],flush=True)
    assert rc==0
    bind=load_parts(name)
    rows,sites,nodes=bind
    assert np.array_equal(r['lane'],rows[:,0])
    print('reasons',np.bincount(rows[:,4]))
    print('minimum',np.min(sites[:,3:],0),'maximum',np.max(sites[:,3:],0))
    stats={}
    for name,sel in picks(r).items():
        use=sel&(rows[:,1]>0)
        n=int(use.sum());count=int(rows[use,2].sum())
        # Subtract one per tree and include children with no accepted lighting.
        seq=indices(rows,len(nodes))
        extra=int(np.sum(np.diff(seq)[use]))
        p=dict(n=n,count=count,splits=extra,wide=count*56+4*n+24*extra,compact=count*24+4*n+24*extra,
             area=r['area'][use].sum())
        print(name,*p.values(),flush=True)
        stats[name]=p
    write(dest/'sizes.json',dict(groups=stats,counts=np.bincount(rows[:,4]),n=len(rows),files={p.name:sha(p) for p in dest.glob('*.bin')}))
def indices(rows,k):
    ptr=rows[:,1]
    markers=(ptr!=0)&(ptr<2**31)
    index=np.flatnonzero(markers)
    positions=(ptr[index]&0x3fffffff).astype(np.int64)-1
    assert positions[0]==0 and (np.diff(positions)>0).all() and positions[-1]<k
    return np.r_[positions,k][np.searchsorted(index,np.arange(len(rows)+1),side='left')]
def load_parts(label):
    folder=L/label
    rows=np.memmap(folder/'roots.bin','<u4','r').reshape(-1,5)
    sites=np.memmap(folder/'sites.bin','<f4','r').reshape(-1,6)
    nodes=np.memmap(folder/'nodes.bin','<u4','r').reshape(-1,6)
    assert rows[:,2].sum()==len(sites)
    assert np.isfinite(sites).all() and np.isfinite(nodes[:,:4].view('f')).all()
    assert (abs(np.linalg.norm(sites[:,3:],axis=1)-1.)<1.e-5).all()
    assert np.array_equal(rows[:,2]>0,rows[:,1]>0)
    assert np.all((rows[:,4]==0)==(rows[:,2]>0))
    return rows,sites,nodes
def picks(r):
    return dict(all=r['risk']>0,blocked=r['blocked']>0,back=r['back']>0,
            both=r['both']>0,center=r['center']>=128,behind=r['behind']>0)
if __name__=='__main__':run(*sys.argv[1:])
