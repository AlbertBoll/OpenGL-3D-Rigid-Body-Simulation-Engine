"""Losslessly encode sorted (emitter, visibility) pairs. Never drop an emitter."""
from paths import *
import numpy as np

def encode(folder, out):
    samples=np.memmap(folder/'samples.bin','<u4','r').reshape(-1,3)
    pairs=np.memmap(folder/'visibility.u32','<u2','r')
    lamps=(folder/'lights.bin').stat().st_size//32
    path=folder/'directions.u32'
    v2=path.is_file()
    colorpath=folder/'colors.u32'
    v3=colorpath.is_file()
    assert not v3 or v2
    version=3 if v3 else 2 if v2 else 1
    magic=[0,0x31434456,0x32434456,0x33434456][version]
    extra=([path] if v2 else [])+([colorpath] if v3 else [])
    tints=np.memmap(colorpath,'<u4','r').reshape(-1,2) if v3 and colorpath.stat().st_size else np.empty((0,2),np.uint32)
    offsetsIn=np.memmap(path,'<u4','r').reshape(-1,2) if v2 and path.stat().st_size else np.empty((0,2),np.uint32)
    size=(255 if v2 else 256)-lamps
    assert lamps>0 and samples[0,0]==0 and 2*int(samples[-1,0])==len(pairs)
    if size<=0:
        # Unrestricted source IDs keep their 32-bit visibility and moment
        # records in place. No codebook, truncation or disabled lights.
        assert v2 and not len(offsetsIn) and not len(tints)
        directory=out/'dictionary.bin'
        np.asarray([magic],'<u4').tofile(directory)
        stride=4 if v3 else 3
        assert (np.diff(samples[:,0].astype(np.int64))%stride==0).all() and len(pairs)%(2*stride)==0
        records=pairs.view('<u4').reshape(-1,stride)
        assert (records[:,0]<lamps).all()
        result=dict(sites=len(samples)-1,lamps=lamps,links=len(records),bytes=pairs.nbytes,
                    offsets=int((records[:,2]!=0).sum()),colors=int((records[:,3]!=0).sum()) if v3 else 0,
                    version=version,original=pairs.nbytes,wide=True,
                    tableSize=0,verifiedAll=True,outputs={directory.name:sha(directory)},
                    inputs={f.name:sha(f) for f in (folder/'samples.bin',folder/'lights.bin',folder/'visibility.u32',*extra)})
        write(out/'codec.json',result)
        return result
    def chunks():
        for first in range(0,len(samples)-1,65536):
            offsets=2*samples[first:first+65537,0].astype(np.int64)
            assert (np.diff(offsets)>=0).all()
            raw=pairs[offsets[0]:offsets[-1]]
            # Every non-empty site starts with the first possible ID zero.
            edges=offsets-offsets[0]
            mask=raw!=0
            values=raw[mask].astype(np.int32)
            edges=np.r_[np.int32(0),np.cumsum(mask,dtype=np.int32)][edges]
            prev=np.r_[(values&255)+1,0]
            prev[edges-1]=0
            delta=values-np.roll(prev,1)[:-1]
            assert ((values&255)<lamps).all() and (delta>=256).all() and (delta>>8==values>>8).all()
            yield first,edges,values,delta,mask,offsets[0],offsets[-1]
    counts=np.zeros(65536,'<i8')
    for _,_,_,d,*_ in chunks():counts+=np.bincount(d,minlength=65536)
    table=np.argsort(-counts,kind='stable')[:size]
    table[counts[table]==0]=256
    codes=np.full(65536,-1,'<i4')
    codes[table]=np.arange(size)
    directory=out/'dictionary.bin'
    np.r_[magic,table].astype('<u4').tofile(directory)
    index=out/'samples.bin'
    links=out/'visibility.u32'
    total=used=colored=0
    with index.open('xb') as data,links.open('xb') as dst:
        for first,edges,values,d,mask,start,end in chunks():
            code=codes[d]
            escaped=code<0
            # VDC2 prefixes a resolved aperture with FF and three signed
            # components. Every original (delta, visibility) follows intact.
            packed=np.cumsum(mask,dtype=np.int32)
            def sparse(rows,first):
                group=rows[first:first+end-start]
                n=np.searchsorted(group[:,0],np.uint32(end))
                ordinal=group[:n,0].astype(np.int64)-start
                assert np.all(np.diff(ordinal)>0) and np.all(ordinal>=0) and mask[ordinal].all()
                return packed[ordinal]-1,group[:n,1]
            idx,angular=sparse(offsetsIn,used)
            tint,value=sparse(tints,colored)
            n=len(idx)
            assert np.all((angular>>24)==1) and np.all((value>>24)==0)
            assert np.all(((value&255)==255)|(((value>>8)&255)==255)|((value>>16)==255))
            used+=n
            colored+=len(tint)
            lengths=1+escaped.astype(np.int32)
            lengths[idx]+=4
            lengths[tint]+=5
            offsets=np.r_[np.int32(0),np.cumsum(lengths,dtype=np.int32)]
            assert total+int(offsets[-1])<2**32
            raw=np.empty(offsets[-1],np.uint8)
            head=offsets[:-1].copy()
            # FF 80 cannot start a canonical signed moment. VDC3 uses
            # that prefix for measured RGB, then the optional normal code.
            at=head[tint]
            raw[at]=255
            raw[at+1]=128
            for byte in range(3):raw[at+2+byte]=value>>(byte*8)
            head[tint]+=5
            at=head[idx]
            raw[at]=255
            for byte in range(3):raw[at+byte+1]=angular>>(byte*8)
            head[idx]+=4
            raw[head]=np.where(escaped,size+(d&255),code)
            raw[head[escaped]+1]=d[escaped]>>8
            # Decode and check each original pair and angular offset.
            head=offsets[:-1].copy()
            if v3:
                tags=np.flatnonzero(raw[head]==255)
                colors=tags[raw[head[tags]+1]==128]
                assert np.array_equal(colors,tint)
                recovered=np.zeros(len(colors),np.uint32)
                for b in range(3):recovered|=raw[head[colors]+2+b].astype(np.uint32)<<(8*b)
                assert np.array_equal(recovered,value)
                head[colors]+=5
            marked=np.flatnonzero(raw[head]==255) if v2 else np.empty(0,np.int32)
            assert np.array_equal(marked,idx)
            if n:
                recovered=np.full(n,0x1000000,np.uint32)
                for b in range(3):recovered|=raw[head[marked]+1+b].astype(np.uint32)<<(8*b)
                assert np.array_equal(recovered,angular)
            head[marked]+=4
            got=raw[head].astype(np.int32)
            long=got>=size
            assert np.array_equal(offsets[1:]-head,1+long.astype(np.int32))
            got[long]=(got[long]-size)+(raw[head[long]+1].astype(np.int32)<<8)
            got[~long]=table[got[~long]]
            sums=np.r_[np.int32(0),np.cumsum((got&255)+1,dtype=np.int32)]
            bases=np.repeat(sums[edges[:-1]],np.diff(edges))
            assert np.array_equal((got&0xff00)+(sums[1:]-bases-1),values)
            rows=samples[first:first+len(edges)-1].copy()
            rows[:,0]=offsets[edges[:-1]].astype(np.uint32)+total
            data.write(rows.tobytes())
            dst.write(raw.tobytes())
            total+=len(raw)
        data.write(np.asarray([total,0,0],'<u4').tobytes())
        dst.write(bytes((-total)%4))
    assert used==len(offsetsIn) and colored==len(tints)
    result=dict(sites=len(samples)-1,lamps=lamps,links=int(counts.sum()),bytes=total,offsets=used,colors=colored,version=version,
                original=pairs.nbytes,tableSize=size,verifiedAll=True,
                inputs={f.name:sha(f) for f in (folder/'samples.bin',folder/'lights.bin',folder/'visibility.u32',*extra)},
                outputs={f.name:sha(f) for f in (directory,index,links)})
    write(out/'codec.json',result)
    print('VDC'+str(result['version']),result['links'],used,total,pairs.nbytes,round(total/pairs.nbytes,4),flush=True)
    return result

if __name__=='__main__':encode(lab/sys.argv[2],scratch(sys.argv[1],3))
