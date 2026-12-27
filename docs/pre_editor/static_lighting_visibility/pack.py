"""Pack solved connected components by geometry. No chart-space resampling or image inputs.
SLV1 is an experimental runtime stream, not a replacement production format.
"""
from sheets import *
from charts import directory
import csv
def basis(v):
    x,y,z=v.T
    return np.stack([np.full_like(x,.2820947918),.4886025119*y,.4886025119*z,.4886025119*x,
                     1.0925484306*x*y,1.0925484306*y*z,.3153915653*(3*z*z-1),
                     1.0925484306*x*z,.5462742153*(x*x-y*y)],axis=1)
def format_sh(sh,normal,fmt):
    n=len(sh)
    if fmt=='rgb':
        target=np.zeros((n,28),'<f2')
        assert abs(sh).max()<=65504.
        target[:,:27]=sh.reshape(n,27)
    elif fmt=='compact':
        # Same normal chromaticity / signed directional luminance convention
        # as tools/directional_lightmap/spatial/encode.py compact.
        target=np.zeros((n,12),'<f2')
        for j in range(0,n,32768):
            sl=slice(j,j+32768)
            a=sh[sl].astype(float)
            y=np.einsum('ijk,k->ij',a,Y)
            col=np.maximum(0,np.einsum('ij,ijk->ik',basis(unit(normal[sl].astype(float))),a))
            lum=col@Y
            col*=np.divide(y[:,0],lum,out=np.zeros_like(lum),where=lum>0)[:,None]
            col[lum==0]=a[lum==0,0]
            assert y[:,0].min()>=0 and np.abs(col).max()<=65504 and np.abs(y).max()<=65504
            target[sl,:3]=col
            target[sl,3:11]=y[:,1:]
    else:raise ValueError(fmt)
    assert np.isfinite(target).all()
    return target.view('<u4')
def solved(plan,solves,limit=0):
    if (L/solves/'composition.json').exists():
        from reuse import assemble
        return assemble(plan,L/solves,limit)
    config=read(L/plan/'plan.json')
    geo=read(L/config['geo']/'meta.json')
    digest=config['siteFile'] if 'siteFile' in config else config['sites']
    assert sha(L/plan/'sites.npy')==digest
    records=[];end=0
    for label in solves.split('+'):
        folder=L/label
        info=read(folder/'start.json')
        assert info['plan']==plan and info['sites']==digest and info['inputHashes']==geo['inputs']
        assert info['rays']==2048 and info['bounces']==6 and info['scene']==geo['scene']
        with (folder/'timing.csv').open() as f:
            for row in csv.DictReader(f):
                if limit and end>=limit:break
                first,n=int(row['first']),int(row['count'])
                path=folder/(str(first)+'.f32')
                assert end==first and path.stat().st_size==120*n and sha(path)==row['sha256']
                end+=n
                records.append((label,first,end,row['sha256']))
    assert end>0 and (not limit or end>=limit)
    result=np.empty((end,30),'<f4')
    for label,i,j,h in records:
        p=L/label/(str(i)+'.f32')
        result[i:j]=np.fromfile(p,'<f4').reshape(-1,30)
        assert hashlib.sha256(result[i:j]).hexdigest()==h
    assert np.isfinite(result).all()
    return result[:(limit or end)],records
insets=np.array([0.,.00001,.0001,.001,.01,.05,.34])
def certified_plan(plan):
    cfg=read(L/plan/'plan.json')
    key=cfg['geo'][0]
    cfg['cert']=cfg.get('cert',key+'FullCert')
    cfg['stencil']=cfg.get('stencil',key+'FullStencil')
    return cfg
def certificate(cfg):
    folder=L/cfg.get('cert',cfg['geo'][0]+'Cert')
    info=read(folder/'report.json')
    assert info['exit']==0 and info['geometry']==read(L/cfg['geo']/'meta.json')['world']
    assert info['tool']['sha']==sha(D/'certify.cpp')
    assert info['maskEnvelope'] and sha(folder/'input.txt')==info['inventory']
    assert Path(info['parameters'][1])==L/cfg['support']
    checks=np.loadtxt(folder/'cert.csv',skiprows=1,delimiter=',')
    # An admitted link must also survive both independent ray checks.
    assert not checks[:,[9,10,11,13,14]].any(),checks.sum(0)
    return folder/'levels.bin'
def topology(plan,limit,cert=True):
    p=L/plan
    cfg=certified_plan(plan)
    s=L/cfg['support']
    assert all(sha(s/name)==h for name,h in cfg['source'].items())
    assert sha(p/'order.npy')==cfg['order'] and sha(p/'indices.npy')==cfg['indices']
    assert sha(L/(cfg['geo'][0]+'Domains')/'patches.bin')==read(L/cfg['mesh']/'rec.json')['domainHash']
    order=np.load(p/'order.npy')
    summary=np.loadtxt(s/'summary.csv',skiprows=1,delimiter=',')
    rows=summary[order]
    take=rows[rows[:,2].cumsum()<=limit,:5].astype(int)
    count=int(take[:,2].sum())
    assert count
    raw=np.memmap(s/'sites.bin','<f4','r').reshape(-1,9)
    rawfaces=np.memmap(s/'faces.bin','<i4','r').reshape(-1,3)
    assert len(raw)==rows[:,2].sum() and len(rawfaces)==rows[:,4].sum()
    indices=np.load(p/'indices.npy')[:count]
    sites=raw[indices]
    assert np.array_equal(sites[:,2:8],np.load(p/'sites.npy',mmap_mode='r')[:count])
    levels=np.fromfile(certificate(cfg),'u1') if cert else np.zeros(len(rawfaces),'u1')
    assert len(levels)==len(rawfaces) and levels.max()<=6
    faces=[];guards=[];at=0
    for sheet,start,num,begin,n in take:
        z=rawfaces[begin:begin+n]
        g=levels[begin:begin+n]
        takeface=(z[:,0]>=0)&(g<6)
        guards.append(g[takeface])
        z=z[takeface]
        assert not len(z) or (z.min()>=start and z.max()<start+num)
        faces.append(z-np.int32(start-at))
        at+=num
    return cfg,take,sites,faces,guards
def bins(uv,tri,span,rate):
    # Conservative binning of exactly the accepted microtriangles.
    wh=np.maximum(1,np.ceil(span*rate).astype('i'))
    p=uv[tri].astype(float)
    lo=np.clip(np.floor((p.min(1)-2.e-6)*rate).astype('i'),0,wh-1)
    hi=np.clip(np.floor((p.max(1)+2.e-6)*rate).astype('i'),0,wh-1)
    d=p[:,1:]-p[:,:1]
    area=d[:,0,0]*d[:,1,1]-d[:,0,1]*d[:,1,0]
    assert (area>0).all()
    # Common hits first. End offsets are absolute word indices.
    rank=np.argsort(-area,kind='stable')
    lo,hi=lo[rank],hi[rank]
    ext=hi-lo+1
    num=ext[:,0]*ext[:,1]
    ix=np.repeat(np.arange(len(num),dtype='i'),num)
    step=np.arange(len(ix),dtype='i')-np.repeat(num.cumsum(dtype='i')-num,num)
    x,y=lo[ix].T
    w=ext[ix,0]
    bid=x+step%w+wh[0]*(y+step//w)
    count=np.bincount(bid,minlength=int(wh.prod()))
    ids=rank[ix[np.argsort(bid,kind='stable')]].astype('<u4')
    assert len(count)==wh.prod() and (not len(ids) or ids.max()<len(tri))
    return wh,count,ids
def stream(plan,solves,tag,fmt,limit=0,variant='raw',rate=8.):
    t=time.time()
    assert tag.isalnum()
    result,records=solved(plan,solves,limit)
    cert=not variant.startswith('legacy')
    cfg,selected,sites,faces,guards=topology(plan,len(result),cert)
    n=len(sites)
    dst=output(tag,n*210+(64<<20))
    key=read(L/cfg['geo']/'meta.json')['scene']
    path,draws=gelm(key)
    ids,_,offset,_,dims=directory(key)
    nt=len(ids)
    blob,q=data(cfg['geo'][0])
    total=sum(map(len,faces))
    uv=sites[:,:2].copy()
    sh=result[:n,:27].reshape(n,9,3)
    if variant not in ('raw','legacy'):
        from reconstruct import adapt
        sh=adapt(variant,plan,sites,faces,result[:n],dst)
    coef=format_sh(sh,sites[:,5:8],fmt)
    head=np.zeros(16,'<u4')
    head[:6]=[0x31564c53,1,0,nt,offset,len(draws)]
    head[6:9]=[coef.shape[1],n,total]
    nb=(nt+15)//16
    mask=np.zeros((nb,2),'<u4')
    slots=[];panels=[]
    for j,(row,f) in enumerate(zip(selected,faces)):
        if not len(f):continue
        s=q[row[0]]
        polys,_=unpack(blob,s)
        slots.append(polys[:,0]*2+np.uint32(s[4]))
        panels.append(np.full(len(polys),j,'<u4'))
    slots=np.concatenate(slots);panels=np.concatenate(panels)
    assert len(set(map(int,slots)))==len(slots) and slots.max()<nt*2
    mask[:,1]=16+2*nb+np.bincount(slots//32,minlength=nb).cumsum()-np.bincount(slots//32,minlength=nb)
    np.bitwise_or.at(mask[:,0],slots//32,np.uint32(1)<<(slots%32))
    origin=16+2*nb+len(slots)
    recordsXY=np.zeros((len(selected),16),'<u4')
    pointers=origin+panels[np.argsort(slots)]*16
    head[9]=origin+recordsXY.size
    head[10]=head[9]+uv.size
    head[11]=head[10]+coef.size
    head[12]=head[11]+3*total
    head[13:]=[len(slots),len(selected),int(cert)]
    hist=np.zeros(1,'i8')
    index=[];at=int(head[12]);pos=int(head[11])
    for j,(row,f) in enumerate(zip(selected,faces)):
        sheet=row[0]
        s=q[sheet]
        span=s[-2:]
        wh,num,refs=bins(uv,f,span,rate)
        item=recordsXY[j]
        item[:9].view('f')[:]=np.r_[s[7:10],s[13:19]]
        item[9:11]=wh
        item.view('f')[11]=rate
        item[12:]=[at,sheet,pos,len(f)]
        hist2=np.bincount(num)
        if len(hist2)>len(hist):hist=np.pad(hist,(0,len(hist2)-len(hist)))
        hist[:len(hist2)]+=hist2
        begin=at+len(num)+1
        index.extend([np.r_[0,num.cumsum()].astype('<u4')+np.uint32(begin),refs*3+np.uint32(pos)])
        pos+=3*len(f)
        at=begin+len(refs)
    assert pos==head[12] and at*4<2**32
    head[2]=at
    p=dst/'stream.bin'
    with p.open('xb') as f:
        assert n<1<<29
        encoded=np.concatenate(faces).view('<u4')
        encoded[:,0]|=np.concatenate(guards).astype('<u4')<<29
        for a in (head,mask,pointers,recordsXY,uv,coef,encoded,*index):
            assert a.dtype.itemsize==4
            f.write(a.tobytes())
        assert f.tell()==at*4
    np.save(dst/'selected.npy',selected)
    info=dict(scene=key,plan=plan,solves=solves,limit=len(result),production=sha(path),tag=tag,fmt=fmt,variant=variant,rate=rate,
              sheets=len(selected),area=q[selected[:,0],6].sum(),n=n,triangles=total,sides=len(slots),newSides=(ids.ravel()[slots]==0).sum(),
              header=head,bytes=p.stat().st_size,sha=sha(p),bins=hist,source=records,packer=sha(D/'pack.py'),elapsed=time.time()-t)
    if cert:info.update(certificate=sha(certificate(cfg)),levels=np.bincount(np.concatenate(guards)))
    write(dst/'record.json',info)
    print(tag,key,len(selected),'sheets',n,'sites',total,'triangles',p.stat().st_size,'bytes','max bin',len(hist)-1,
          'mean',round(np.arange(len(hist))@hist/hist.sum(),2),'in',round(time.time()-t,1),flush=True)
if __name__=='__main__':
    args=sys.argv[1:]
    stream(*args[:4],int(args[4]) if len(args)>4 else 0,*args[5:6],*map(float,args[6:]))
