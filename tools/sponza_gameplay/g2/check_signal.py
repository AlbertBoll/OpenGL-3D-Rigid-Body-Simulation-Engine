"""Replay the actual packed addresses of support02. No edits, no camera-dependent placement."""
from encode import *
def queries():
    query=W/'query02'
    run=W/'support02'
    rec=read(query/'record.json')
    attested=read(run/'files.json')
    report=read(run/'summary.json')
    assert not report['failedSegments'] and report['paths']==doc['coverage']
    assert attested['query.bin']==rec['query']==sha(query/'query.bin')
    assert rec['pixels']==sha(query/'pixels.bin') and doc['probes']['support02/summary.json']==sha(run/'summary.json')
    assert all(sha(run/n)==h for n,h in attested.items())
    p=words(query/'pixels.bin',3,'<f4')
    lane=words(query/'query.bin',3)[:,0]
    a=words(run/'result.bin',7)
    assert len(a)==len(lane)==len(p)==rec['rows']
    m=read(G/'meta.json')
    assert rec['geometry']==m['world'] and doc['geometry']==sha(G/'meta.json') and m['world']==sha(G/'world.f32')
    row=np.searchsorted(np.cumsum([r['count'] for r in m['rows']]),lane//2,side='right')
    both=np.array([r['two'] for r in m['rows']])[row]
    visible=np.zeros(len(lane),bool)
    opposite=np.full(len(lane),-1,int)
    def groups():
        for j,label in enumerate(rec['labels']):
            ids=np.flatnonzero(p[:,0]==j)
            if label=='Mounts':
                # One independently ordered ray batch per fixture.
                for lamp in range(29):yield ids[p[ids,1]==lamp]
            else:yield ids
    for ids in groups():
        n=len(ids)-int(both[ids].sum())//2
        idx=ids[:n]
        visible[idx]=True
        peers=idx[both[idx]]
        assert len(peers)==len(ids[n:])
        assert np.array_equal(lane[peers]^1,lane[ids[n:]]) and np.array_equal(p[peers],p[ids[n:]])
        opposite[peers]=ids[n:]
        opposite[ids[n:]]=peers
    assert np.all((opposite>=0)==both)
    return rec,report,p,lane,a,m,row,visible,opposite

def dispersion(rec,p,a,m,row,visible):
    # Propagate the solver's pre-filter dispersion proxy over the same
    # positive-weight support before and after the final extra paths.
    proxy=np.zeros((len(a),2))
    spec=spread.accepted()
    for k,name in [(0,'baseflow'),(2,'cellplan'),(3,'planes'),(4,'coverflow')]:
        initial,_=variance.combined(name)
        sigma=np.repeat(initial[:,28,None],2,axis=1)
        del initial
        r=spec['evidence'][name]
        sl=slice(r['start'],r['start']+r['size'])
        with np.load(spread.FOLDER/'origins.npz') as old,np.load(spread.RESULT/'averages.npz') as final:
            idx=old['index'][sl]
            assert np.array_equal(sigma[idx,0],old['original'][sl,28])
            sigma[idx,1]=final['combined'][sl,28]
        if name in ('baseflow','coverflow'):
            small,_=load('microplan')
            tight=np.load(W/name/'tight.npy')
            n=read(W/'microplan/plan.json')['base']
            mask=np.ones(len(sigma)+len(tight),bool)
            mask[tight]=False
            full=np.empty((len(mask),2),'<f4')
            full[mask]=sigma
            full[tight]=(small[:n] if k==0 else small[n:])[:,28,None]
            sigma=full
        use=a[:,0]==k
        weights=a[use,4:].view('<f4')
        for j in range(3 if k==3 else 1):
            proxy[use]+=sigma[a[use,1+j]]*weights[:,j,None]
    result={}
    for i,label in enumerate(rec['labels']):
        use=(p[:,0]==i)&visible
        summary=dict(count=int(use.sum()))
        for j,key in enumerate(('before','after')):
            x=proxy[use,j]
            bad=use&(proxy[:,j]>spread.LIMIT)
            names,counts=np.unique([m['rows'][k]['material'] for k in row[bad]],return_counts=True)
            summary[key]=dict(above=int(bad.sum()),materials=dict(zip(names.tolist(),counts.tolist())),
                              mean=float(x.mean()),percentiles=np.percentile(x,[50,99,99.9,100]))
        result[label]=summary
        print(label,summary['count'],summary['before']['above'],summary['after']['above'],flush=True)
    return result

def resolve(pack,key):
    assert pack.startswith('package') and pack.isalnum() and key.startswith('decode') and key.isalnum()
    out=W/key
    assert not out.exists()
    streams.g.room(4.21)
    folder=W/pack
    cfg=read(T/'structure.json')
    rec,report,p,lane,a,m,row,visible,opposite=queries()
    proof=read(folder/'package.json')
    assert sha(T/'structure.json')==proof['config'] and sha(G/'admitted.json')==proof['inputs']
    for name,k in [(HIGH,'gehf'),(BASE,'gelm')]:pin(folder/name,proof[k])
    def part(file,offset,shape,digest):
        d=np.memmap(folder/file,'<u4','r',offset=offset,shape=shape)
        assert hashlib.sha256(d).hexdigest()==digest
        return d,offset+d.nbytes
    directory,start=part(BASE,cfg['descriptor'],(cfg['offset']//3,3),cfg['files']['linear.bin'])
    atlas,end=part(BASE,start,(3,4096*1636,2),proof['encoding']['base']['texture'])
    assert end==proof['baseBytes']
    grid,tree=cfg['grid'],cfg['tree']
    pre,nextbyte=part(HIGH,56,(grid[10],),cfg['files']['prefix.bin'])
    panels,nextbyte=part(HIGH,nextbyte,(grid[7],6),proof['encoding']['planes']['sha'])
    _,nextbyte=part(HIGH,nextbyte,(grid[2]-grid[11],),cfg['files']['suffix.bin'])
    assert nextbyte==56+4*grid[2]
    nodes,nextbyte=part(HIGH,nextbyte,(tree[10],),cfg['files']['tree.bin'])
    cells,nextbyte=part(HIGH,nextbyte,(tree[15],6),proof['encoding']['cellplan']['sha'])
    contact,nextbyte=part(HIGH,nextbyte,(tree[5]-tree[15],6),proof['encoding']['coverflow']['sha'])
    _,nextbyte=part(HIGH,nextbyte,(2,),cfg['files']['tail.bin'])
    assert nextbyte+32==proof['highBytes']
    world=words(G/'world.f32',9,'<f4').reshape(-1,3,3)
    seq=words(W/'secondary2/direct.bin',2)
    side=np.searchsorted(seq[:,0],lane)
    blocks=directory[lane>>5]
    bit=np.left_shift(np.uint32(1),lane&31)
    mask=blocks[:,0]
    x=mask&(bit-1)
    rank=np.unpackbits(x.view('u1').reshape(-1,4),axis=1).sum(1).astype('<u4')
    assert np.array_equal(seq[side,0],lane) and (mask&bit).all()
    assert np.array_equal((blocks[:,2]&0x7fffffff)+rank,side)
    values=np.full((len(a),3),np.nan)
    for j in range(0,len(lane),8192):
        end=min(j+8192,len(lane))
        sub=slice(j,end)
        tri=world[lane[sub]//2].astype(float)
        normal=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))*np.where(lane[sub,None]&1,-1.,1.)
        b=basis(normal)
        signal=np.full((len(b),9,3),np.nan)
        kind=a[sub,0]
        idx=a[sub,1:4]
        w=a[sub,4:].view('<f4')
        assert (w>=0).all() and np.allclose(w.sum(1),1.)
        direct=kind<2
        if np.any(direct):
            ids=side[sub][direct]
            assert np.array_equal(idx[direct,0],seq[ids,1]&0x7fffffff)
            v=np.ascontiguousarray(atlas[:,ids,:].transpose(1,0,2)).reshape(-1,6)
            signal[direct]=compact_decode(v)
        for k,points in [(2,cells),(4,contact)]:
            use=kind==k
            if use.any():signal[use]=decode(points[idx[use,0]])
        use=kind==3
        if use.any():
            taps=panels[idx[use]].reshape(-1,6)
            coeff=decode(taps).reshape(-1,3,9,3)
            signal[use]=np.einsum('ij,ijkl->ikl',w[use],coeff)
        values[sub]=np.maximum(0.,np.einsum('ij,ijk->ik',b,signal))
    assert np.isfinite(values).all()
    luminance=values@Y
    cloth={}
    for material in ['Velvet - red','Velvet - green','Velvet - blue']:
        use=np.array([r['material']==material for r in m['rows']])[row]&(lane%2==0)
        assert use.any() and (opposite[use]>=0).all()
        back=opposite[use]
        delta=np.linalg.norm(values[use]-values[back],axis=1)
        def stat(v):return np.percentile(v,[0,10,50,90,100])
        cloth[material]=dict(pairs=len(back),front=stat(luminance[use]),reverse=stat(luminance[back]),delta=stat(delta),
             distinct=int(np.sum(delta>1.e-6)),reverseVisible=int(visible[back].sum()))
    witnesses={}
    for name,items in report['witness'].items():
        ix=np.array([d['index'] for d in items])
        assert len(ix)==4 and all(d['lane']==lane[d['index']] and not d['blocked'] for d in items)
        witnesses[name]=dict(Y=luminance[ix],RGB=values[ix],address=a[ix,0],materials=[d['material'] for d in items])
    perMaterial={}
    for material in sorted({r['material'] if i<349 else 'fixture' for i,r in enumerate(m['rows'])}):
        ids=np.array([(r['material'] if i<349 else 'fixture')==material for i,r in enumerate(m['rows'])])[row]
        if not ids.any():continue
        perMaterial[material]=dict(count=int(ids.sum()),kinds=np.bincount(a[ids,0],minlength=5),Y=np.percentile(luminance[ids],[1,50,99]))
    noise=dispersion(rec,p,a,m,row,visible)
    out.mkdir()
    write(out/'signal.json',dict(package=sha(folder/'package.json'),proof=sha(W/'support02/files.json'),query=sha(W/'query02/record.json'),
               program=sha(Path(__file__)),count=len(a),paths=report['paths'],stored=hashlib.sha256(values).hexdigest(),
               kinds=np.bincount(a[:,0],minlength=5),cloth=cloth,witness=witnesses,measured=perMaterial,dispersion=noise))
    print('Signed signal',len(a),'kinds',np.bincount(a[:,0]),'cloth',cloth)
    print('Witnesses',[(name,v['Y'].mean()) for name,v in witnesses.items()])
if __name__=='__main__':
    if sys.argv[1]=='input':
        rec,_,_,lane,a,m,row,visible,opp=queries()
        print(len(lane),np.bincount(a[:,0]),int(visible.sum()),int((opp>=0).sum()))
    else:resolve(*sys.argv[1:])
