"""Use the original full encoders and geometry, replacing only the authenticated estimates."""
import sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
ADDED=[HERE/n for n in ['peaks.py','peaks_run.py','microextra.py','peaks_result.py','pack_peaks.py','backing.py','remaining.py']]

def run(key):
    from guard import W,job,read,sha
    assert key=='package02'
    dec=read(W/'dgeo/admitted.json')
    prev=W/'package01/package.json'
    older=read(prev)
    disk=read(W/'lastpass/plan.json')['disk']
    inside=[Path(k) for k in older['code']]+ADDED
    assert dec['go'] and dec['storage']['package']==disk['package']
    sources=[prev,W/'dgeo/admitted.json',W/'complete/structure.json',W/'install01/installed.json',W/'post02/integrity.json']
    sources.extend(W/k/'result.json' for k in [*older['results'],'priority','microextra','lastpass'])
    sources.extend([W/'lastpass/assessment.json',W/'lastpass/plan.json'])
    sources.extend(W/'tailscores'/k/'assessment.json' for k in ['priority','microextra'])
    pending=disk['package']+disk['review']
    job(key,[sys.executable,'-B',Path(__file__),'encode',W/key],inside+sources,'layout',pending=pending)
    proof=read(W/key/'package.json')
    assert proof['inputs']==sha(W/'dgeo/admitted.json') and proof['config']==sha(W/'complete/structure.json')
    assert proof['baseBytes']+proof['highBytes']==disk['package']
    print('Verified complete file lengths',proof['baseBytes'],proof['highBytes'],proof['scene'])

def encode_all(out):
    import peaks_result as p,encode as e,remaining
    from peaks_result import W,doc,G,T,SHOW,SCENE,DEPTH,read,sha,pin,put,BASE,np,streams,gc,json
    assert out==W/'package02' and out.resolve()==out
    disk=read(W/'lastpass/plan.json')['disk']
    assert streams.g.room(4.21)>doc['storage']['entryFloor']+disk['package']+disk['review']
    assert all(sha(Path(k))==h for k,h in doc['pins'].items())
    assert all(sha(W/k)==h for k,h in doc['probes'].items())
    import backing
    backing.mount(streams,'package01')
    cfg,source=streams.current(False)
    previous=W/'package01/package.json'
    prior=read(previous)
    assert prior['inputs']==sha(G/'admitted.json') and prior['config']==sha(T/'structure.json')
    assert prior['scene']==sha(SHOW/SCENE)==read(W/'install01/installed.json')['current']
    assert read(W/'install01/manifest.json')['record']==sha(previous)
    assert prior['source']==sha(W/'install01/G1.gescene')==source['scene']
    assert cfg['high']==doc['surface'] and doc['combined']==cfg['base']+cfg['depth']
    assert set(prior['code'])==set(map(str,e.files))
    for k,h in prior['code'].items():pin(Path(k),h)
    assert e.selected() and e.variance.accepted() and e.spread.accepted()
    for k,h in prior['results'].items():pin(W/k/'result.json',h)
    results=dict(prior['results'])
    total=dict(prior['generation'])
    tails={}
    for key in p.TARGETS:
        spec=p.accepted(key)
        data=W/key/'result.json'
        result=read(data)
        assert result['count']==spec['count'] and result['admitted']==sha(G/'admitted.json')
        assert result['paths']==spec['count']*2048 and result['sites']==spec['sites']
        digest=p.hashlib.sha256()
        for j,b in p.field.verify(key,result['segments'],True):digest.update(b)
        assert digest.hexdigest()==result['solved']
        for part,records in result['records'].items():
            for filename,h in records.items():pin(W/part/filename,h)
        results[key]=sha(data)
        total['additional']+=spec['extra']*2048
        total['excludedHoldouts']+=spec['held']*2048
        tails[key]=sha(p.OUT/key/'assessment.json')
    spec=read(W/'lastpass/plan.json')
    assert spec['selector']==sha(HERE/'remaining.py') and spec['count']==spec['extra']+spec['held']
    results['lastpass']=sha(W/'lastpass/result.json')
    total['additional']+=spec['extra']*2048
    total['excludedHoldouts']+=spec['held']*2048
    assert sum(read(W/k/'result.json')['paths'] for k in results)==total['initial']+total['additional']+total['excludedHoldouts']

    def source_array(name):
        data,xyz=remaining.source(name)
        if name not in ('baseflow','coverflow'):return data,xyz
        micro,fine=p.revised('microplan')
        base=name=='baseflow'
        n=read(W/'microplan/plan.json')['base']
        sl=slice(0,n) if base else slice(n,None)
        tight=W/name/'tight.npy'
        pin(tight,read(W/name/'plan.json')['selection'])
        idx=np.load(tight)
        if base:
            pin(W/'baseplan/sites.npy',read(W/'baseplan/plan.json')['sites'])
            original=np.load(W/'baseplan/sites.npy',mmap_mode='r')
        else:
            pin(W/'cover05/sites.bin',read(W/'cover05/outputs.json')['sites.bin'])
            original=e.words(W/'cover05/sites.bin',6,'<f4')
        keep=np.ones(len(original),bool)
        keep[idx]=False
        assert keep.sum()==len(data) and np.array_equal(original[idx],fine[sl])
        assert np.array_equal(original[keep],xyz)
        values=np.empty((len(original),30),'<f4')
        values[keep]=data
        values[idx]=micro[sl]
        return values,original

    score={}
    def base(fp,w,h):
        score['base']=e.base_grid(fp,w,h,cfg)
        gc.collect()
    def detail(add,name,count):
        score[name]=e.detail(add,name,count)
        gc.collect()
    e.source_array=source_array
    result=streams.emit(out,cfg,source,base,detail)
    scene=read(G/'input.gescene')
    original=read(W/'install01/G1.gescene')
    preview=original['view'].pop('irradianceField')
    assert scene==original and scene['sceneId']=='96dcf5ea39ca73fb'
    assert original['view']['reflectionVisibility']['sha256']==sha(SHOW/DEPTH)
    scene['view'].update(directionalLightmap=dict(uri='project://Assets/Directional Lightmaps/'+BASE,sha256=result['gelm']),
           lightingSha256=result['body'],lightingQuality='High Fidelity')
    bound=out/'bound.gescene'
    put(bound,(json.dumps(scene,ensure_ascii=True,allow_nan=False,separators=(',',':'))+'\n').encode())
    result.update({k:prior[k] for k in ('additional','assessment','variance','band','spread','refined')})
    result.update(archive=preview,scene=sha(bound),inputs=sha(G/'admitted.json'),rig=doc['rig'],results=results,
                  code={str(k):sha(k) for k in e.files+ADDED},encoding=score,generation=total,
                  earlier=sha(previous),tails=tails,finalAssessment=sha(W/'lastpass/assessment.json'))
    assert read(bound)==scene and all(prior[k]!=result[k] for k in ['gelm','gehf','body','scene'])
    put(out/'package.json',result)
    print('Ready to inspect',result['gelm'],result['gehf'],result['body'],result['scene'],e.memory(),flush=True)

if __name__=='__main__':
    if sys.argv[1]=='encode':encode_all(Path(sys.argv[2]))
    else:run(sys.argv[1])
