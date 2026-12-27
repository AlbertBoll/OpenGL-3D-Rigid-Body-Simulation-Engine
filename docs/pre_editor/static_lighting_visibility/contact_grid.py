"""Reindex a checked cell grid without inventing a face, bin entry, or vertex.
In each oriented sheet retain only the tighter guards and referenced vertices.
"""
from common import D,Path
import sys
# The earlier stand-alone compiler imports its observer from a second
# campaign. Restore local module search after loading that compiler.
_before=list(sys.path)
try:
    from rescue import volume_inputs
finally:
    sys.path[:]=_before
if str(D) not in sys.path[:1]:
    sys.path.insert(0,str(D))
from compare import confirm
assert Path(confirm.__code__.co_filename).resolve()==D/'compare.py'
from pack import certified_plan,certificate
from common import *
def source(src):
    folder=L/src
    record=read(folder/'record.json')
    assert confirm(record['scene'],src)['sha']==record['sha']
    assert record['layout']==2 and record['fmt']=='rgb' and len(record['plans'])==2
    old=np.memmap(folder/'stream.bin','<u4','r')
    path=L/record['parent']/'selected.npy'
    assert sha(path)==record['selected']
    return old,np.load(path),record
def accept(name):
    plan,meta,record=volume_inputs(name)
    cfg=certified_plan(plan)
    path=L/cfg['support']
    assert all(sha(path/k)==v for k,v in cfg['source'].items())
    new=np.fromfile(L/name/'states.bin','u1').reshape(-1,2)[:,1]
    used=np.fromfile(L/name/'used.bin','u1')
    f=L/plan/'indices.npy'
    assert sha(f)==cfg['indices']
    used=used[np.load(f)].astype(bool)
    assert used.sum()==record['used']
    raw=np.memmap(path/'faces.bin','<i4','r').reshape(-1,3)
    old=np.fromfile(certificate(cfg),'u1')
    assert len(new)==len(old)==len(raw) and new.max()==6
    admit=(raw[:,0]>=0)&(old<6)
    assert np.all(new[~admit]==6) and np.all(new[admit]>=old[admit])
    original=np.loadtxt(path/'summary.csv',skiprows=1,delimiter=',',usecols=range(5),dtype='i8')
    order=L/plan/'order.npy'
    assert sha(order)==cfg['order']
    rows=original[np.load(order)]
    assert np.array_equal(original[:,1],original[:,2].cumsum()-original[:,2])
    assert np.array_equal(original[:,3],original[:,4].cumsum()-original[:,4])
    parts=[]
    for panel,start,sites,first,count in rows:
        sl=slice(first,first+count)
        z=raw[sl][admit[sl]]-np.int32(start)
        assert not len(z) or (z.min()>=0 and z.max()<sites)
        # The archived order inside a panel is exactly the construction order.
        parts.append((new[sl][admit[sl]],old[sl][admit[sl]],z))
    assigned=read(L/plan/'plan.json')
    pos=np.load(L/plan/'sites.npy',mmap_mode='r')
    assert sha(L/plan/'sites.npy')==assigned['siteFile'] and len(pos)==len(used)
    return plan,used,rows,parts
def directory(n,lanes):
    blocks=(n+15)//16
    masks=np.zeros((blocks,2),'<u4')
    group=lanes>>5
    assert len(group)>0 and lanes[-1]<2*n and np.all(lanes[1:]>lanes[:-1])
    np.bitwise_or.at(masks[:,0],group,np.uint32(1)<<(lanes&31))
    nums=np.bincount(group,minlength=blocks)
    masks[:,1]=16+2*blocks+nums.cumsum()-nums
    return masks
def prune(src,volumes,width):
    old,which,desc=source(src)
    assert width in (6,10,14)
    states=[];selected=[];retain=[]
    for expected,name in zip(desc['plans'],volumes,strict=True):
        plan,used,rows,parts=accept(name)
        assert expected==plan
        states.extend(parts);retain.append(used);selected.append(rows)
    assert np.array_equal(which,np.concatenate(selected))
    keep=np.concatenate(retain)
    assert len(keep)==old[7] and len(states)==old[14]
    sizes=which[:,2]
    orig=old[int(old[9])-16*len(states):old[9]].reshape(-1,16)
    assert np.array_equal(orig[:,13],sizes.cumsum()-sizes)
    elem=np.array([(a<6).sum() for a,b,c in states],'i')
    active=elem>0
    assert np.all(elem<=orig[:,15])
    # Traverse the original side bits. All admitted primitive IDs must
    # still point to the same frame after compacting the panel directory.
    count=int(old[3])
    stop=16+2*((count+15)//16)
    slots=np.flatnonzero(np.unpackbits(old[16:stop:2].copy().view('u1'),bitorder='little'))
    first=stop+len(slots)
    ids=(old[stop:first]-np.uint32(first))//16
    ok=active[ids]
    slots=slots[ok]
    target=stop+len(slots)
    mask=directory(count,slots)
    table=(target+16*(active.cumsum()[ids[ok]]-1)).astype('<u4')
    assert np.all(table>=target)
    head=old[:16].copy()
    head[1]=3 if width==6 else 2
    head[6:9]=[width,keep.sum(),elem.sum()]
    head[13:15]=[len(slots),active.sum()]
    head[9]=target+16*int(active.sum())
    head[10]=int(head[9])+int(keep.sum())*2
    gap=width*int(keep.sum())
    head[11]=int(head[10])+gap
    head[12]=int(head[11])+2*int(elem.sum())
    # Organize like the final geometry store but preserve virtual word
    # offsets in the record. The actual coefficient store is separate.
    data=np.empty(len(old)-int(old[11]-old[10]),'<u4')
    data[16:stop]=mask.ravel()
    data[stop:target]=table
    data[head[9]:head[10]]=old[old[9]:old[10]].reshape(-1,2)[keep].ravel()
    cursor=int(head[12])-gap
    face=int(head[10]);at=0;entry=target;refs=0
    for j,(a,b,z) in enumerate(states):
        row=orig[j]
        u=int(row[13]);amount=int(sizes[j]);prev=int(row[14]);total=int(row[15])
        v=keep[u:u+amount]
        assert total==len(a)
        if not active[j]:
            assert not v.any()
            continue
        # Validate the complete input tuple, then remove any unproven face.
        triangle=old[prev:prev+2*total].reshape(-1,2)
        assert np.array_equal(z[:,0],triangle[:,0]&65535) and np.array_equal(z[:,1],triangle[:,0]>>16)
        assert np.array_equal(z[:,2],triangle[:,1]&65535) and np.array_equal(b,triangle[:,1]>>16)
        admitted=a<6
        ids=z[admitted]
        used=np.zeros(amount,bool)
        used[ids]=True
        assert np.array_equal(used,v)
        remap=np.cumsum(v,dtype='<u4')-np.uint32(1)
        verts=remap[ids]
        assert verts.max()<v.sum() and np.array_equal(np.flatnonzero(v)[verts],ids)
        n=len(verts)
        tri=data[face:face+2*n].reshape(-1,2)
        tri[:,0]=verts[:,0]|(verts[:,1]<<16)
        tri[:,1]=verts[:,2]|(a[admitted].astype('<u4')<<16)
        h=data[entry:entry+16]
        h[:12]=row[:12]
        h[12:]=[cursor+gap,at,face+gap,n]
        at+=int(v.sum());face+=2*n;entry+=16
        # Preserve prior order and every fine subcell mask exactly. A
        # reference disappears iff the target face has been rejected.
        offset=int(row[12]);k=int(row[9])*int(row[10])+1
        base=offset+k
        headOld=old[offset:base]-np.uint32(base)
        oldRefs=old[base:base+int(headOld[-1])]
        passed=admitted[oldRefs&65535]
        prefix=np.empty(len(passed)+1,'<u4')
        prefix[0]=0
        np.cumsum(passed,dtype='<u4',out=prefix[1:])
        headNew=prefix[headOld]
        kept=oldRefs[passed]
        low=(admitted.cumsum(dtype='<u4')-np.uint32(1))[kept&65535]
        assert int(headNew[-1])==len(kept) and np.array_equal(np.flatnonzero(admitted)[low],kept&65535)
        data[cursor:cursor+k]=headNew+np.uint32(cursor+k+gap)
        cursor+=k
        data[cursor:cursor+len(kept)]=(kept&0xffff0000)|low
        cursor+=len(kept)
        refs+=len(kept)
    assert face+gap==head[12] and entry==head[9] and at==head[7]
    assert cursor+gap<2**29
    head[2]=cursor+gap
    data[:16]=head
    return data[:cursor],keep,desc,refs
def make(src,vol1,vol2,width,tag):
    t=time.monotonic()
    out=output(tag,200<<20)
    data,used,prior,refs=prune(src,(vol1,vol2),int(width))
    with (out/'geometry.bin').open('xb') as f:data.tofile(f)
    u=np.packbits(used,bitorder='little')
    with (out/'keep.bin').open('xb') as f:u.tofile(f)
    assert sha(out/'geometry.bin')==hashlib.sha256(data).hexdigest()
    assert sha(out/'keep.bin')==hashlib.sha256(u).hexdigest()
    write(out/'result.json',dict(src=src,source=prior['sha'],plans=prior['plans'],parents=list(prior['parents']),production=prior['production'],
        scene=prior['scene'],volumes=[vol1,vol2],pinned=[sha(L/p/'result.json') for p in (vol1,vol2)],
        layout=data[:16],before=prior['header'],refs=refs,geometry=sha(out/'geometry.bin'),keep=sha(out/'keep.bin'),
        bytes=int(data[2])*4,geometryBytes=data.nbytes,script=sha(D/'contact_grid.py'),seconds=time.monotonic()-t))
    print(tag,int(data[2])*4,'total bytes',data.nbytes,'geometry',data[:16],refs,'refs',time.monotonic()-t,flush=True)
def layout(tag):
    p=L/tag
    record=read(p/'result.json')
    parent=L/record['src']
    assert sha(parent/'stream.bin')==record['source'] and sha(gelm(record['scene'])[0])==record['production']
    assert sha(D/'contact_grid.py')==record['script'] and sha(p/'geometry.bin')==record['geometry']
    assert sha(p/'keep.bin')==record['keep'] and [sha(L/n/'result.json') for n in record['volumes']]==record['pinned']
    grid=np.memmap(p/'geometry.bin','<u4','r')
    mask=np.unpackbits(np.fromfile(p/'keep.bin','u1'),bitorder='little')[:record['before'][7]].astype(bool)
    assert np.array_equal(grid[:16],record['layout']) and mask.sum()==grid[7]
    return record,grid,mask
if __name__=='__main__':make(*sys.argv[1:])
