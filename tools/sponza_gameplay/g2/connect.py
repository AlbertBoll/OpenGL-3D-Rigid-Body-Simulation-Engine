"""Append the separately reachable contact forest to the original packed BSP."""
from topology import *
core=W/'topology'
final=W/'complete'
C=W/'cover05'
def combine():
    cfg=read(core/'structure.json')
    for k,h in cfg['files'].items():assert sha(core/k)==h
    for k,h in read(C/'outputs.json').items():assert sha(C/k)==h
    assert read(C/'cost.json')['code']==0 and not (C/'bad.bin').stat().st_size
    assert sha(HERE/'cover.cpp')==read(C/'job.json')['files'][str(HERE/'cover.cpp')]
    old=np.memmap(core/'tree.bin','<u4','r')
    h=old[:16].copy()
    assert list(h)==cfg['tree'] and len(old)==h[10] and h[11]==3 and (h[12:]==0).all()
    normals=old[16:h[9]].reshape(-1,3)
    nodes=old[h[9]:].reshape(-1,3)
    roots=words(C/'roots.bin',5)
    n=int(roots[:,2].sum())
    assert np.all(roots[:,1:3]) and not roots[:,4].any() and n*24==(C/'sites.bin').stat().st_size
    ids,addr,tree,dirs,parts=st.trees(C,n)
    assert np.array_equal(ids,roots[:,0])
    pairs=words(W/'secondary2/direct.bin',2)
    assert np.isin(ids,pairs[pairs[:,1]>=TAG,0],assume_unique=True).all()
    assert (parts[:,0]&16==0).all() and (parts[:,0]&3>0).all() and ((parts[:,0]>>2)&3>0).all()
    head=h.copy()
    head[2]+=tree[2]
    head[4]+=tree[4]
    head[5]+=tree[5]
    head[9]=16+3*int(head[2])
    head[11:]=[4,len(ids),int(head[9])+3*int(head[4]),h[4],h[5]]
    mask=st.directory(N,ids)
    assert head[2]<1<<27 and head[4]<1<<30 and head[5]<1<<30
    mask[:,1]+=head[13]-np.uint32(16)
    head[10]=head[13]+mask.size+len(ids)
    head[1]=head[10]+6*int(head[5])+2
    addr+=np.where(addr&st.CUT,h[5],h[4]).astype('<u4')
    a=parts[:,0]&3
    b=(parts[:,0]>>2)&3
    parts[:,0]+=h[2]<<np.uint32(5)
    parts[:,2]+=np.where((a==2)&(b==2),h[4],h[5]).astype('<u4')
    assert np.array_equal(dirs[(parts[:,0]>>5)-h[2]],words(C/'nodes.bin',6)[:,:3])
    assert (addr>=TAG).all() and (addr[addr<0xc0000000]&st.ORD>=h[4]).all()
    out=final/'tree.bin'
    final.mkdir()
    with out.open('xb') as f:
        for data in [head,normals,dirs,nodes,parts,mask,addr]:
            assert data.dtype==np.uint32
            data.tofile(f)
        assert f.tell()==4*head[10]
    cfg['files']['tree.bin']=sha(out)
    cfg.update(tree=head,high=(cfg['grid'][2]+int(head[1]))*4,initial=sha(core/'structure.json'),
               secondary=dict(cover=C.name,proof=sha(C/'outputs.json'),count=n,roots=len(ids),nodes=len(parts),normals=len(dirs),
                              builder=sha(Path(__file__))))
    cfg['totalBytes']=cfg['high']+88
    entry=read(W/'entry.json')['observations']
    assert entry['gameplay']['freeMiB']==2440 and entry['depthRebinds']>0
    base=cfg['base'];depth=cfg['depth'];high=cfg['high'];available=cfg['baseline']
    # Count the 44-layer GERV once. This is the same, already charged GERV
    # at the G1 Gameplay minimum. Do not credit removal of the preview.
    # Also check an entire extra base + depth upload, and a surface swap
    # on the current pair. Legacy allocation overlap is itself disallowed.
    peak={'legacyConservative':2*(base+depth)+high+2*MiB,'dualSurfaceNetOfInstalledDepth':base+2*high+2*MiB}
    room=available-max(peak.values())
    cfg.update(peak=peak,forecastFree=room,entry=sha(W/'entry.json'),depthReused=depth,
               absoluteDual=depth+base+2*high+2*MiB)
    assert room>1260*MiB and base+depth<=256*MiB
    write(final/'structure.json',cfg)
    print('tree',head,'GEHF',high,'charged',base+depth+high,'projected reserve',room/MiB,'MiB',flush=True)

def plan_groups():
    import csv
    cfg=read(final/'structure.json')
    spec=sha(final/'structure.json')
    with (W/'secondary2/contact.csv').open() as f:contacts=list(csv.DictReader(f))
    tight=np.array([int(r['index']) for r in contacts],dtype='<u4')
    assert len(tight)==18 and all(1.e-9<float(r['height'])<float(r['gap']) for r in contacts)
    before=words(W/'outerscan/outside.bin',9)
    assert not np.isin(tight,before[:,0]).any()
    coat=np.fromfile(C/'tight.bin','<u4')
    assert (coat[1:]>coat[:-1]).all()
    data=words(C/'sites.bin',6,'<f4')
    assert len(data)==cfg['secondary']['count']
    base=np.load(W/'baseplan/sites.npy',mmap_mode='r')
    assert len(base)==1365355
    small=[]
    for name,values,pick in [('baseflow',base,tight),('coverflow',data,coat)]:
        small.append(values[pick])
        mask=np.ones(len(values),bool);mask[pick]=False
        d=W/name
        d.mkdir()
        np.save(d/'tight.npy',pick)
        plan(d,values[mask],layout=spec,total=len(values),excepted=len(pick),selection=sha(d/'tight.npy'))
    d=W/'microplan'
    d.mkdir()
    plan(d,np.vstack(small),layout=spec,base=len(tight),cover=len(coat),cpu=True,deviceControl=sha(W/'gapcpu03/nanometres.json'))
    counts={k:read(W/k/'plan.json')['count'] for k in ['planes','cellplan','baseflow','coverflow','microplan']}
    assert sum(counts.values())==cfg['grid'][7]+cfg['tree'][5]+len(base)
    print(counts,'all',sum(counts.values()),'block bytes',sum(counts.values())*120)
if __name__=='__main__':
    if sys.argv[1]=='combine':combine()
    elif sys.argv[1]=='plan':plan_groups()
    else:raise ValueError(sys.argv)
