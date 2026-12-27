"""Lossless topology packing for a newly solved pair. Existing GEHF layout 3."""
from spatial import *
from compact_grid import triangles
CUT=np.uint32(1<<30)
LEAF=np.uint32(1<<31)
ORD=CUT-np.uint32(1)

def trees(path,nsite,retain=None):
    roots=np.memmap(path/'roots.bin','<u4','r').reshape(-1,5)
    old=np.memmap(path/'nodes.bin','<u4','r').reshape(-1,6)
    # A direct GELM answer can carry a complete one-point region. Never
    # omit a branch, an orientation or a required alternate footprint.
    active=roots[:,1]!=0
    if retain is not None:
        assert retain.dtype==bool and len(retain)==nsite
        for i in range(0,len(roots),262144):
            x=roots[i:i+262144,1]
            active[i:i+len(x)]&=(x<LEAF)|retain[np.where(x>=LEAF,x&ORD,0)]
    addr=roots[active,0]
    root=roots[active,1]
    inverse=np.arange(nsite,dtype='<u4') if retain is None else np.cumsum(retain,dtype='<u4')-np.uint32(1)
    count=nsite if retain is None else int(retain.sum())
    def index(q):
        branch=(q>0)&(q<LEAF)
        item=q>=LEAF
        n=q&ORD
        assert np.all((n[branch]>0)&(n[branch]<=len(old))) and np.all(n[item]<nsite)
        if retain is not None:assert np.all(retain[n[item]])
        n[branch]-=np.uint32(1)
        n[item]=inverse[n[item]]
        return np.where(branch,2,item.astype('u4')).astype('<u4'),n
    normal,ind=np.unique(old[:,:3].copy().view('V12').ravel(),return_inverse=True)
    normal=normal.view('<u4').reshape(-1,3)
    assert len(normal)<1<<27 and len(old)<int(CUT)
    nodes=np.zeros((len(old),3),'<u4')
    nodes[:,0]=ind.astype('<u4')<<5
    nodes[:,1]=old[:,3]
    del ind
    # The physical flag is on the incoming edge in the source, on the
    # actual node in the compact tree. All child links are pre-order.
    def flags(q):
        branch=q[(q>0)&(q<LEAF)]
        nodes[(branch&ORD)-np.uint32(1),0]|=(branch&CUT)>>26
    flags(root)
    flags(old[:,4])
    flags(old[:,5])
    kind,offset=index(root)
    packed=LEAF|np.where(kind==1,CUT,np.uint32(0))|offset
    assert np.all(np.diff(addr.astype('i8'))>0)
    assert (len(nodes)==0 or np.isfinite(normal.view('<f4')).all())
    for j in range(0,len(old),262144):
        s=slice(j,j+262144)
        src=old[s];v=nodes[s]
        assert np.array_equal(normal[v[:,0]>>5],src[:,:3])
        a,x=index(src[:,4])
        b,y=index(src[:,5])
        assert np.all((a+b)>0)
        v[:,0]|=a|(b<<2)
        v[:,2]=np.where((a==2)&(b==2),y,np.where(a==1,x,np.where(b==1,y,0)))
        nxt=np.arange(j+1,j+1+len(v),dtype='<u4')
        assert np.array_equal(np.where(a==1,v[:,2],nxt)[a>0],x[a>0])
        rhs=np.where(b==1,v[:,2]+(a==1),np.where(a==2,v[:,2],nxt))
        assert np.array_equal(rhs[b>0],y[b>0])
    h=np.zeros(16,'<u4')
    h[:7]=[0x31505342,16+normal.size+nodes.size+6*count+2,len(normal),len(addr),len(nodes),count,6]
    h[8:12]=[16,16+normal.size,16+normal.size+nodes.size,3]
    return addr,packed,h,normal,nodes

def grid(out,base,regions,chartOffset,retain=None):
    z=np.memmap(base/'grid.bin','<u4','r')
    assert z[0]==0x32564c53 and z[1]==2 and z[2]==len(z) and z[3]==N and not z[6] and z[10]==z[11]
    a,b=int(z[11]),int(z[12])
    faces,palette,escapes=triangles(z[a:b].reshape(-1,2))
    nsite=(regions/'sites.bin').stat().st_size//24
    ids,address,tree,normals,nodes=trees(regions,nsite,retain)
    lookup=np.load(W/'planes/lanes.npy',mmap_mode='r')
    slots=np.flatnonzero(lookup>=0).astype('<u4')
    assert len(slots)==z[13] and np.all(lookup[ids]<0)
    old=16+2*((N+15)//16)
    at=old+len(ids)+len(slots)
    p0=old+len(slots)
    panels=z[p0:z[9]].reshape(-1,16).copy()
    assert len(panels)==z[14]
    assert np.array_equal(z[old:p0],p0+lookup[slots]*16)
    entry=np.zeros(N*2,'<u4')
    entry[ids]=address
    entry[slots]=z[old:p0]+np.uint32(len(ids))
    nonzero=np.flatnonzero(entry).astype('<u4')
    mask=directory(N,nonzero)
    table=entry[nonzero]
    assert len(table)==at-old and np.array_equal(table[table>=LEAF],address)
    hdr=z[:16].copy()
    hdr[1]=3
    hdr[4]=chartOffset
    hdr[6]=6
    hdr[9]=at+panels.size
    hdr[10]=hdr[9]+int(z[7])*2
    hdr[11]=hdr[10]+int(z[7])*6
    hdr[12]=hdr[11]+len(faces)
    hdr[13]=len(table)
    delta=int(hdr[12])-b
    assert delta>0
    hdr[2]=len(z)+delta
    tree[7]=hdr[2]
    bins=z[b:].copy()
    panels[:,14]=(panels[:,14]-z[11])//2+hdr[11]+np.uint32(1+palette)
    pos=0
    for p in panels:
        assert p[12]==b+pos
        width=int(p[9])*int(p[10])+1
        p[12]+=np.uint32(delta)
        assert bins[pos]==pos+b+width
        bins[pos:pos+width]+=np.uint32(delta)
        pos=int(bins[pos+width-1])-int(hdr[12])
    assert pos==len(bins)
    def save(name,parts,expected):
        with (out/name).open('xb') as fp:
            for x in parts:
                assert x.dtype==np.uint32
                x.tofile(fp)
            assert fp.tell()==expected*4
    save('prefix.bin',[hdr,mask,table,panels,z[z[9]:z[10]]],hdr[10])
    save('suffix.bin',[faces,bins],hdr[2]-hdr[11])
    save('tree.bin',[tree,normals,nodes],tree[10])
    save('tail.bin',[np.array([hdr[2],tree[0]],'<u4')],2)
    size=88+4*(int(hdr[2])+int(tree[1]))
    return dict(grid=hdr,tree=tree,palette=palette,escapes=escapes,totalBytes=size,
                files={p.name:sha(p) for p in out.glob('*.bin')})

def build(out,cells,secondary,selection='all'):
    ref=W/secondary
    lanes=np.memmap(ref/'direct.bin','<u4','r').reshape(-1,2)
    count=len(lanes)
    assert count==6817652 and np.all(lanes[1:,0]>lanes[:-1,0])
    width=4096
    height=4*((count+4*width-1)//(4*width))
    assert height<=4096
    offset=3*((N+15)//16)+count
    use=None if selection=='all' else np.load(W/selection/'keep.npy',mmap_mode='r')
    result=grid(out,W/'grid',W/cells,offset,use)
    info=read(geo/'admitted.json')
    base=40+(geo/'input.gescene').stat().st_size+sum(36+len(k.encode()) for k in info['inputs'])+60*len(meta['rows'])+4*offset+24*width*height
    gerv=(W/'reflection/depth.gerv').stat().st_size-88
    assert base<=info['cap'][0] and gerv<=info['cap'][2]
    peak=2*(base+gerv)+result['totalBytes']+(2<<20)
    remaining=info['free']-peak
    result.update(width=width,height=height,offset=offset,base=base,gerv=gerv,forecastFree=remaining,
                  planes=sha(W/'planes/plan.json'),cells=cells,direct=sha(ref/'direct.bin'),
                  source=sha(geo/'admitted.json'),selection=selection,secondary=secondary)
    print(result,flush=True)
    assert remaining>max(info['reserve'],1260<<20)
    write(out/'structure.json',result)

if __name__=='__main__':build(Path(sys.argv[1]),*sys.argv[2:])
