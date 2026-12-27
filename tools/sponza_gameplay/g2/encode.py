"""Write final, all-address streams from authenticated solver blocks. No screenshots enter this path."""
from collect import *
import stencil,encode_day,opponent_fit,pack,gc,time,variance,spread
from encode_day import fit,decode,format_sh
from streams import BASE,HIGH,SHOW,SCENE,DEPTH,T,pin,put
V=ROOT/'docs/pre_editor/static_lighting_visibility'
S=ROOT/'tools/cinematic_day'
files=[HERE/n for n in ('collect.py','stencil.py','layout_input.py','streams.py','encode.py','variance.py','spread.py')]+[
    S/'field.py',S/'encode_day.py',S/'concentrated.py',V/'pack.py',V/'opponent_fit.py',V/'opponent.py',V/'common.py']
def selected():
    q=read(W/'additional/plan.json')
    assert q['rule']==sha(S/'concentrated.py') and q['supplement']==doc['source']
    assert q['micro']['selected']==0 and q['micro']['result']==sha(W/'microplan/result.json')
    for row in q['evidence']:assert row['record']==sha(W/row['original']/'result.json')
    if not q['extra']:
        assert q['held']==q['count']==0 and not any(row['selected'] for row in q['evidence'])
        return False
    proof=read(W/'averages/assessment.json')
    assert proof['plan']==sha(W/'additional/plan.json') and proof['solver']==sha(W/'additional/result.json')
    assert proof['assessment']==sha(W/'averages/holdout.npz')
    assert proof['held']==q['held'] and proof['extra']==q['extra'] and q['count']==q['held']+q['extra']
    return True

def source_array(name):
    data,xyz=spread.combined(name)
    if name not in ('baseflow','coverflow'):return data,xyz
    # The isolated, tighter CPU placements have their own clip. Restore
    # those exact lanes before following the original address directory.
    tight=np.load(W/name/'tight.npy')
    cfg=read(W/name/'plan.json')
    assert cfg['selection']==sha(W/name/'tight.npy')
    base=name=='baseflow'
    a=read(W/'microplan/plan.json')
    micro,fine=load('microplan')
    part=slice(0,a['base']) if base else slice(a['base'],None)
    if base:
        original=np.load(W/'baseplan/sites.npy',mmap_mode='r')
        assert sha(W/'baseplan/sites.npy')==read(W/'baseplan/plan.json')['sites']
    else:
        original=words(W/'cover05/sites.bin',6,'<f4')
        assert sha(W/'cover05/sites.bin')==read(W/'cover05/outputs.json')['sites.bin']
    mask=np.ones(len(original),bool)
    mask[tight]=False
    assert mask.sum()==len(data) and len(tight)==len(micro[part])
    assert np.array_equal(original[tight],fine[part]) and np.array_equal(original[mask],xyz)
    full=np.empty((len(original),30),'<f4')
    full[tight]=micro[part]
    full[mask]=data
    return full,original

def memory():
    import psutil
    return (shutil.disk_usage(W).free,psutil.virtual_memory().available)

def error_stats():
    return dict(count=0,absY=0.,signedY=0.,peakY=0.,absRGB=0.,peakRGB=0.,angular=0.,zero=0)

def compare(s,ref,packed,n):
    assert ref.shape==packed.shape and packed.shape==(len(n),9,3) and np.isfinite(packed).all()
    b=basis(n)
    x,y=[np.maximum(0,np.einsum('ij,ijk->ik',b,r)) for r in (ref,packed)]
    delta=y-x
    error=delta@Y
    s['count']+=len(ref)
    s['absY']+=float(abs(error).sum())
    s['signedY']+=float(error.sum())
    s['peakY']=max(s['peakY'],float(abs(error).max()))
    s['absRGB']+=float(abs(delta).sum())/3.
    s['peakRGB']=max(s['peakRGB'],float(abs(delta).max()))
    s['angular']+=float(((packed-ref)**2).sum())/(4.*np.pi)
    s['zero']+=int(np.count_nonzero((x@Y==0.)&(y@Y>1.e-5)))

def finalize(s):
    n=s['count']
    return dict(n=n,normalMAE=s['absY']/n,normalBias=s['signedY']/n,peakY=s['peakY'],
           normalRGB=s['absRGB']/n,peakRGB=s['peakRGB'],rmsRGB=math.sqrt(s['angular']/(3.*n)),visibleZeros=s['zero'])

def compact_decode(values):
    half=values.view('<f2').astype(float)
    assert not np.any(half[:,11]) and np.isfinite(half).all()
    dc=half[:,:3]
    y=dc@Y
    tint=dc/np.maximum(1.e-8,y[:,None])
    c=np.empty((len(values),9,3))
    c[:,0]=tint*y[:,None]
    c[:,1:]=half[:,3:11,None]*tint[:,None,:]
    return c

def base_grid(fp,w,h,cfg):
    seq=words(W/'secondary2/direct.bin',2)
    assert len(seq)==cfg['lanes']<=w*h and w==4096
    start=time.monotonic()
    print('Base',len(seq),memory(),flush=True)
    cells,positions=source_array('cellplan')
    extra,additional=source_array('baseflow')
    grid=np.zeros((3,w*h,2),'<u4')
    score=error_stats()
    for j in range(0,len(seq),32768):
        sl=slice(j,min(len(seq),j+32768))
        lane=seq[sl,1]
        vals=np.empty((len(lane),6),'<u4')
        for use,raw,points in [(lane<2**31,cells,positions),(lane>=2**31,extra,additional)]:
            ids=lane[use]&np.uint32(0x7fffffff)
            if len(ids):
                x=raw[ids,:27].reshape(-1,9,3).astype(float)
                n=unit(points[ids,3:].astype(float))
                bits=format_sh(x,n,'compact')
                vals[use]=bits
                compare(score,x,compact_decode(bits),n)
        grid[:,sl,:]=vals.reshape(-1,3,2).transpose(1,0,2)
    assert score['count']==len(seq) and not np.any(grid[:,len(seq):])
    grid.tofile(fp)
    result=dict(seconds=time.monotonic()-start,error=finalize(score),texture=hashlib.sha256(grid).hexdigest())
    print('Base complete',result,memory(),flush=True)
    return result

def detail(add,name,count):
    start=time.monotonic()
    print('Begin',name,count,memory(),flush=True)
    data,xyz=source_array(name)
    report={}
    if name=='planes':data,report=stencil.filtered(data)
    assert len(data)==len(xyz)==count
    score=error_stats()
    digest=hashlib.sha256()
    for j in range(0,count,16384):
        sl=slice(j,j+16384)
        raw=data[sl,:27].reshape(-1,9,3).astype(float)
        n=unit(xyz[sl,3:].astype(float))
        words=fit(format_sh(raw,n,'rgb'),n,1.)
        decoded=decode(words)
        assert np.array_equal(decoded[:,0],raw[:,0].astype('<f2'))
        compare(score,raw,decoded,n)
        block=words.tobytes()
        digest.update(block)
        add(block)
        if j and not j%1048576:print(name,j,time.monotonic()-start,memory(),flush=True)
    assert score['count']==count
    result=dict(seconds=time.monotonic()-start,error=finalize(score),filter=report,bytes=count*24,sha=digest.hexdigest())
    print('Complete',name,finalize(score),memory(),flush=True)
    return result

def create(out):
    assert out.parent==W and out.resolve()==out and out.name.startswith('package')
    assert streams.g.room(4.21)>(40<<30)+doc['storage']['package']+doc['storage']['review']
    assert all(sha(Path(k))==h for k,h in doc['pins'].items())
    assert all(sha(W/k)==h for k,h in doc['probes'].items())
    cfg,source=streams.current()
    assert cfg['high']==doc['surface'] and doc['combined']==cfg['base']+cfg['depth']
    results={k:sha(W/k/'result.json') for k in jobs}
    assert sum(read(W/k/'result.json')['count'] for k in jobs)==doc['storage']['n']
    assert sum(read(W/k/'result.json')['blocks'] for k in jobs)==doc['storage']['blocks']
    assert sum(read(W/k/'result.json')['paths'] for k in jobs)==doc['storage']['rays']
    assert sha(G/'source.json')==doc['source']
    assert selected()
    band=variance.accepted()
    local=spread.accepted()
    for k in ('additional','variance','spread'):results[k]=sha(W/k/'result.json')
    score={}
    def base(fp,w,h):
        score['base']=base_grid(fp,w,h,cfg)
        gc.collect()
    def put_detail(add,name,count):
        score[name]=detail(add,name,count)
        gc.collect()
    result=streams.emit(out,cfg,source,base,put_detail)
    scene=read(G/'input.gescene')
    original=read(SHOW/SCENE)
    preview=original['view'].pop('irradianceField')
    assert scene==original and scene['sceneId']=='96dcf5ea39ca73fb'
    assert original['view']['reflectionVisibility']['sha256']==sha(SHOW/DEPTH)
    scene['view'].update(directionalLightmap=dict(uri='project://Assets/Directional Lightmaps/'+BASE,sha256=result['gelm']),
           lightingSha256=result['body'],lightingQuality='High Fidelity')
    bound=out/'bound.gescene'
    put(bound,(json.dumps(scene,ensure_ascii=True,allow_nan=False,separators=(',',':'))+'\n').encode())
    assert read(bound)==scene
    q=read(W/'additional/plan.json')
    result.update(archive=preview,scene=sha(bound),inputs=sha(G/'admitted.json'),rig=doc['rig'],results=results,
                  code={str(k):sha(k) for k in files},encoding=score,additional=sha(W/'additional/plan.json'),
                  assessment=sha(W/'averages/assessment.json'),variance=sha(W/'variance/plan.json'),
                  band=sha(W/'bandmean/assessment.json'),spread=sha(W/'spread/plan.json'),
                  refined=sha(W/'refined/assessment.json'),
                  generation=dict(allSites=doc['storage']['n'],initial=doc['storage']['rays'],
                      additional=(q['extra']+band['extra']+local['extra'])*2048,
                      excludedHoldouts=(q['held']+band['held']+local['held'])*2048))
    put(out/'package.json',result)
    print('Ready to inspect',result['gelm'],result['gehf'],result['body'],result['scene'],memory(),flush=True)

if __name__=='__main__':
    if sys.argv[1]=='emit':create(Path(sys.argv[2]))
    elif sys.argv[1]=='verify':
        stencil.verify_source()
        a,p=load('microplan')
        n=unit(p[:,3:].astype(float))
        sh=a[:,:27].reshape(-1,9,3).astype(float)
        for decoder,bits in [(compact_decode,format_sh(sh,n,'compact')),(decode,fit(format_sh(sh,n,'rgb'),n,1.))]:
            stats=error_stats()
            compare(stats,sh,decoder(bits),n)
            print('Check',decoder.__name__,finalize(stats))
    else:raise ValueError(sys.argv)
