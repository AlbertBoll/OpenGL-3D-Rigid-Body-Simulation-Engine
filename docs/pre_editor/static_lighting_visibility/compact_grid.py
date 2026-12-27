"""Lossless geometry packing for the two disjoint receiver directories.
All plane, vertex, order, index and orientation bits must round-trip.
"""
from contact_grid import layout,directory
from reach_detail import audit,load_parts
from common import *
leaf=0x80000000
cut=0x40000000
def lanes(mask):
    return np.flatnonzero(np.unpackbits(mask[:,0].copy().view('u1'),bitorder='little'))
def tree(head,name):
    audit(name)
    roots,points,nodes=load_parts(name)
    roots=roots[roots[:,1]!=0]
    assert len(roots) and len(nodes)<cut and len(points)<cut
    # Canonical pre-order. If there are two branches we need only a
    # right child pointer. With leaves we need only the first leaf ID.
    def kind(q):return np.where(q>=leaf,1,np.where(q>0,2,0)).astype('<u4')
    def checked(q):
        ids=(q&(cut-1)).astype('<u4')
        term=kind(q)
        m=term==2
        assert ids[m].min()>0 and ids[m].max()<=len(nodes)
        assert np.all(ids[term==1]<len(points))
        return term,np.where(m,ids-np.uint32(1),ids).astype('<u4')
    left,right=nodes[:,4],nodes[:,5]
    a,first=checked(left)
    b,second=checked(right)
    k,start=checked(roots[:,1])
    old=np.r_[roots[:,1],nodes[:,4:].ravel()]
    tag=kind(old)
    index=(old[tag==2]&(cut-1))-np.uint32(1)
    assert np.array_equal(np.sort(index),np.arange(len(nodes)))
    assert np.array_equal(np.sort(old[tag==1]&0x7fffffff),np.arange(len(points)))
    physical=np.empty(len(index),'<u4')
    physical[index]=(old[tag==2]&cut)>>30
    # The same plane orientation often occurs in many distinct cuts.
    # Share equal 96-bit patterns. This must preserve even signed zero.
    key,ix=np.unique(nodes[:,:3].copy().view('V12').reshape(-1),return_inverse=True)
    normals=key.view('<u4').reshape(-1,3)
    assert len(normals)<2**27
    values=np.empty((len(nodes),3),'<u4')
    values[:,0]=(ix.astype('<u4')<<5)|(physical<<4)|(b<<2)|a
    values[:,1]=nodes[:,3]
    both=(a==2)&(b==2)
    values[:,2]=np.where(both,second,np.where(a==1,first,np.where(b==1,second,0)))
    newRoots=(np.uint32(leaf)|np.where(k==1,np.uint32(cut),np.uint32(0))|start)
    # Reconstruct every old branch and its physical-cut flag.
    assert np.all(a+b>0)
    assert np.array_equal(normals[values[:,0]>>5],nodes[:,:3]) and np.array_equal(values[:,1],nodes[:,3])
    def link(which,id):
        x=which==2
        y=which==1
        result=np.zeros(len(id),'<u4')
        result[x]=(id[x]+1)|(((values[id[x],0]>>4)&1)<<30)
        result[y]=np.uint32(leaf)|id[y]
        return result
    rev0=values[:,0]&3
    rev1=(values[:,0]>>2)&3
    nxt=np.arange(1,len(values)+1,dtype='<u4')
    payload=values[:,2]
    assert np.array_equal(link(rev0,np.where(rev0==1,payload,nxt)),left)
    second=np.where(rev1==1,payload+(rev0==1),np.where(rev0==2,payload,nxt))
    assert np.array_equal(link(rev1,second),right)
    assert np.all(newRoots&leaf)
    assert np.array_equal(link(np.where(newRoots&cut,1,2),newRoots&(cut-1)),roots[:,1])
    hdr=np.zeros(16,'<u4')
    hdr[0]=0x31505342
    hdr[2:7]=[len(normals),len(roots),len(nodes),len(points),6]
    hdr[8:12]=[16,16+normals.size,16+normals.size+values.size,3]
    hdr[1]=int(hdr[10])+6*len(points)+2
    return roots[:,0],newRoots,np.r_[hdr,normals.ravel(),values.ravel()]
def triangles(z):
    # Preserve the original triplet, winding, order and guard. A common
    # signed edge pair uses one code. Escapes store both original words.
    a=(z[:,0]&65535).astype('i')
    b=(z[:,0]>>16).astype('i')
    c=(z[:,1]&65535).astype('i')
    g=z[:,1]>>16
    delta=np.column_stack([b-a,c-a])
    within=np.all((delta>=-32768)&(delta<=32767),1)
    bits=delta.astype('<i2').view('<u4').ravel()
    value,ix,count=np.unique(bits,return_counts=True,return_inverse=True)
    order=np.argsort(-count,kind='stable')
    rev=np.empty(len(order),'<u4')
    rev[order]=np.arange(len(order),dtype='<u4')
    pos=rev[ix]
    use=within&(pos<8192)
    fields=value[order[:8192]]
    addr=a.astype('<u4')|(pos<<16)|(g<<29)
    escape=z[~use]
    addr[~use]=(6<<29)|np.arange(len(escape),dtype='<u4')
    assert np.all((addr>>29==6)==~use) and len(escape)<2**29
    # Independent inverse of every output code.
    unpacked=np.empty_like(z)
    w=addr[use]
    delta=fields[(w>>16)&8191].view('<i2').reshape(-1,2).astype('i')
    v=(w&65535).astype('i')
    unpacked[use,0]=v|((v+delta[:,0])<<16)
    unpacked[use,1]=(v+delta[:,1])|((w>>29)<<16)
    unpacked[~use]=escape[addr[~use]&0x1fffffff]
    assert np.array_equal(z,unpacked)
    return np.r_[np.array([len(fields)],'<u4'),fields,addr,escape.ravel()],len(fields),len(escape)
def make(index,verify,tag):
    started=time.monotonic()
    record,d,kept=layout(index)
    assert d[1]==3 and d[6]==6
    proof=read(L/verify/'result.json')
    parts=proof['parts']
    ref=read(L/parts/'result.json')
    assert sha(L/parts/'result.json')==proof['source']
    assert sha(L/verify/'run.json')==proof['exe'] and not read(L/verify/'run.json')['exit']
    out=output(tag,160<<20)
    sl,sc,region=tree(d,parts)
    n=int(d[3]);stop=16+2*((n+15)//16)
    p0=stop+int(d[13])
    ids=lanes(d[16:stop].reshape(-1,2))
    assert len(ids)==d[13]
    shift=len(sl)
    p1=p0+shift
    owner=np.r_[ids,sl]
    order=np.argsort(owner)
    mask=directory(n,owner[order])
    pointers=np.r_[d[stop:p0]+np.uint32(shift),sc][order]
    assert np.array_equal(lanes(mask),owner[order])
    assert np.array_equal(pointers[(pointers&leaf)>0],sc)
    assert np.array_equal(pointers[pointers<leaf]-np.uint32(shift),d[stop:p0])
    count=int(d[8])
    coef=int(d[11]-d[10])
    end=int(d[12])-coef
    faces,palette,extra=triangles(d[d[10]:end].reshape(-1,2))
    hdr=d[:16].copy()
    hdr[9:12]+=np.uint32(shift)
    hdr[12]=int(hdr[11])+len(faces)
    hdr[13]=len(owner)
    distance=int(hdr[12])-int(d[12])
    hdr[2]=int(d[2])+distance
    region[7]=hdr[2]
    h=d[p0:d[9]].reshape(-1,16).copy()
    h[:,14]=np.uint32(int(hdr[11])+1+palette)+(h[:,14]-d[11])//2
    h[:,12]=(h[:,12].astype('i8')+distance).astype('<u4')
    bins=d[end:].copy()
    offset=0
    for row in h:
        assert row[12]==int(hdr[12])+offset
        k=int(row[9])*int(row[10])+1
        bins[offset:offset+k]=(bins[offset:offset+k].astype('i8')+distance).astype('<u4')
        offset=int(bins[offset+k-1])-int(hdr[12])
    assert offset==len(bins)
    # Every reference word, side bit, coordinate and panel frame next to
    # its original pre-compaction location. Offsets are the only difference.
    geom=np.r_[hdr,mask.ravel(),pointers,h.ravel(),d[d[9]:d[10]],faces,bins]
    assert geom.dtype==region.dtype==np.uint32 and len(geom)+coef==hdr[2]
    assert np.array_equal(geom[hdr[9]:hdr[10]],d[d[9]:d[10]])
    orig=d[p0:d[9]].reshape(-1,16)
    prior=geom[p1:hdr[9]].reshape(-1,16)
    assert np.array_equal(prior[:,:12],orig[:,:12]) and np.array_equal(prior[:,13::2],orig[:,13::2])
    assert np.array_equal(prior[:,14]-hdr[11]-1-palette,(orig[:,14]-d[11])//2)
    for row,old in zip(prior,orig):
        offset=int(row[12])-coef
        previous=int(old[12])-coef
        k=1+int(row[9])*int(row[10])
        assert np.array_equal(geom[offset:offset+k]-row[12],d[previous:previous+k]-old[12])
        assert np.array_equal(geom[offset+k:int(geom[offset+k-1])-coef],d[previous+k:int(d[previous+k-1])-coef])
    for a,name in [(geom,'geometry.bin'),(region,'tree.bin')]:
        with (out/name).open('xb') as f:a.tofile(f)
        assert sha(out/name)==hashlib.sha256(a).hexdigest()
    total=4*(int(hdr[2])+int(region[1]))
    write(out/'result.json',dict(index=index,indexHash=sha(L/index/'result.json'),verification=verify,verifiedHash=sha(L/verify/'result.json'),
       parts=parts,source=proof['source'],script=sha(D/'compact_grid.py'),grid=hdr,region=region[:16],
       geometry=sha(out/'geometry.bin'),tree=sha(out/'tree.bin'),entries=palette,explicit=extra,faces=count,
       bytes=total,priorBytes=record['bytes']+ref['detailBytes'],seconds=time.monotonic()-started))
    print(tag,total,record['bytes']+ref['detailBytes']-total,'saved',hdr,region[:16],flush=True)
if __name__=='__main__':make(*sys.argv[1:])
