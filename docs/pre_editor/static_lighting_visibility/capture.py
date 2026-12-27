"""Private Release x64 captures. Close only this process. No global input, save or settings change."""
from common import *
from private import P,prefs,home,frag,exe
import csv,subprocess,psutil,contextlib
sys.path.insert(1,str(D.parent/'lighting_transport'))
try:
    from observe import close
finally:
    sys.path.remove(str(D.parent/'lighting_transport'))
def proj(view):
    if view in ('Aisle','Terrace','Walk','Stairs','Gallery','Portal'):
        folder='registeredCases' if view in ('Stairs','Gallery','Portal') else 'registered'
        stamp=read(L/folder/(view+'.json'))
        assert all(sha(path)==h for path,h in stamp['pins'].items())
        return Path(stamp['project']),stamp['scene']
    if view in ('Bistro','Sponza'):
        return P/'Showcase'/('Bistro.geproject' if view=='Bistro' else 'GEngine Showcase.geproject'),view
    assert view in ('Dome','Hall','Source','Passage','Grazing','Contact') or view.startswith('test')
    return P/'Temple'/('Baked'+('' if view=='Dome' else view)+'.geproject'),'Temple'
def check(path,label):
    rec=read(L/(label+'-copies.json'))
    return all(sha(P/rel)==h for rel,(_,h,_) in rec.items() if rel.endswith(('.geproject','.gescene','.gelm','.gerv','.gematerial')))
def opening_space(path,key):
    # Environment, mesh and texture caches are keyed by the descriptor
    # path, even for different cameras from the same project. Reserve for a
    # complete cold fill unless a closed visit and its actual cache agree.
    previous=[]
    for f in [*L.glob('*/opening.csv'),*L.glob('qVisits/*/opening.csv')]:
        if (f.parent/'finish.json').is_file():
            previous.append((f.stat().st_mtime,f.parent))
    cached=0
    if previous:
        init=read(max(previous)[1]/'start.json')
        if path==Path(init['command'][2] if 'command' in init else init['project']):
            cached=sum(p.stat().st_size for p in (prefs/'DerivedTextures-v1').glob('*.gdt'))
    cold={'Sponza':3760,'Bistro':2176,'Temple':1312}[key]
    return max(832<<20,(cold<<20)-cached)
def install(build,shader):
    assert (L/build).resolve().parent==L
    release=P/'Release'
    assert sha(L/build/exe.name)==read(L/build/'build.json')['exe']
    for a,b in [(L/build/exe.name,release/exe),(shader,release/frag)]:
        assert b.resolve()==b
        if not b.exists() or sha(b)!=sha(a):shutil.copyfile(a,b)
        assert sha(a)==sha(b)
def waitFor(cond,seconds,process):
    t=time.time()
    while time.time()-t<seconds and process.poll() is None:
        room(256<<20)
        if cond():return
        time.sleep(.12)
    raise RuntimeError(('timeout or unexpected exit',seconds,process.poll()))
def standard_series(view,name):
    # Keep the exact project cache key across diagnostic and Editor visits.
    # Verify both private copies and permit only the scene's unique ID to vary.
    assert name.startswith('Series') and name.isalnum()
    src,key=proj(view)
    base=L/'qVisits'
    r=read(base/(name+'.json'))
    descriptor=src.parent/('Lighting Series'+key+'.geproject')
    scene=src.parent/'Assets/Scenes'/('Lighting '+name+'.gescene')
    start=src.parent/read(src)['startupScene'][10:]
    assert r['view']==view and not r['pack'] and r['source']==[str(src),sha(src),str(start),sha(start)]
    assert descriptor.resolve()==descriptor==Path(r['project']) and scene.resolve()==scene==Path(r['copy'])
    assert sha(descriptor)==sha(base/(name+'.geproject'))==r['descriptor'] and sha(scene)==r['scene']
    current=read(descriptor)
    assert src.parent/current['startupScene'][10:]==scene
    current['startupScene']=read(src)['startupScene']
    assert current==read(src)
    stamped=read(scene)
    stamped['sceneId']=read(start)['sceneId']
    assert stamped==read(start) and 'lightingQuality' not in stamped['view']
    return descriptor,scene,base/(name+'.json')
@contextlib.contextmanager
def session(build,shader,view,label,signals=False,control=False,timing=False,pose=None,series=''):
    path,key=proj(view)
    if series:path,scene,stamp=standard_series(view,series)
    out=output(label,opening_space(path,key))
    if series:
        for src,dest in [(path,'start.geproject'),(scene,'start.gescene')]:
            shutil.copyfile(src,out/dest)
            assert sha(src)==sha(out/dest)
        write(out/'series.json',dict(name=series,meta=sha(stamp),project=sha(path),scene=sha(scene),
              host=sha(D/'capture.py'),driver=sha(D/'compare.py')))
    assert check(path,'Temple' if key=='Temple' else 'Showcase')
    install(build,shader)
    for name in ['scene-views.txt','imgui.ini','display.txt','ui-scale.txt']:
        source=F/('fixedHall' if key=='Temple' else 'regressAfter')/('start-'+name)
        if name=='scene-views.txt' and pose:source=pose
        shutil.copyfile(source,prefs/name)
        shutil.copyfile(source,out/('start-'+name))
    e=env(home/'Temp')
    e.pop('SLV_TWO_LAYOUT',None)
    e.pop('SLV_MASK_TABLE',None)
    if read(L/build/'build.json').get('cutouts'):
        meta=read(shader.parent/'provenance.json')
        assert meta['cutouts'] and meta['result']==sha(shader)
        table=L/meta['binding']
        binding=read(table/'bindings.json')
        assert table.parent==L and table.resolve()==table and meta['inputs']==sha(table/'bindings.json')
        assert binding['scene']==key and binding['record']==sha(table/'directory.txt')
        assert all(sha(path.parent/k)==v for k,v in binding['inputs'].items())
        e['SLV_MASK_TABLE']=str(table/'directory.txt')
        write(out/'dispatch.json',dict(source=meta['binding'],file=binding['record'],inputs=meta['inputs']))
    if read(L/build/'build.json').get('split'):
        identity=read(shader.parent/'provenance.json')
        assert identity['split'] and identity['result']==sha(shader)
        assert identity['layout'] in read(L/build/'build.json')['layouts']
        e['SLV_TWO_LAYOUT']=str(identity['layout'])
    e.update(USERPROFILE=str(home),LOCALAPPDATA=str(home/'AppData/Local'),APPDATA=str(home/'AppData/Roaming'),
        GENGINE_REVIEW_LOADING_TRACE=str(out/'opening.csv'),GENGINE_REVIEW_DERIVED_TRACE=str(out/'derived.csv'))
    if build.startswith('engine3') and not timing:e['SLV_MOTION']='1'
    if signals:e['SLV_SIGNALS']='1'
    if control:e['SLV_ORIGINAL_PROJECTION']='1'
    if timing:e.update(GENGINE_PASS_TIMING_OUTPUT=str(out),GENGINE_STUDY_FRAME_CLOCK='1')
    command=[str(P/'Release'/exe),'--project',str(path)]
    t=time.time()
    with (out/'console.log').open('xb') as f:
        start=subprocess.STARTUPINFO()
        start.dwFlags|=subprocess.STARTF_USESHOWWINDOW
        start.wShowWindow=4
        process=subprocess.Popen(command,env=e,cwd=out,stdout=f,stderr=f,startupinfo=start,creationflags=subprocess.CREATE_NO_WINDOW)
        print(label,view,process.pid,flush=True)
        pp=psutil.Process(process.pid)
        write(out/'start.json',dict(utc=t,view=view,key=key,command=command,exe=sha(P/'Release'/exe),shader=sha(shader),build=build,
            shaderFile=shader,signals=signals,control=control,pid=process.pid,space=room(),project=sha(path),timing=timing))
        try:
            def ready():
                trace=out/'opening.csv'
                if not trace.exists():return False
                txt=trace.read_text(errors='replace')
                if 'mark,refused-or-cancelled' in txt:raise ValueError('scene admission refused')
                if 'mark,input-enabled' in txt:
                    assert ',1920,1080,1920,1080,4,' in txt
                    return True
            waitFor(ready,230,process)
            time.sleep(2.2)
            write(out/'ready.json',dict(t=time.time()-t,rss=pp.memory_info().rss,peak=pp.memory_info().peak_wset))
            print(label,'ready',round(time.time()-t,2),flush=True)
            yield out,process
        finally:
            if process.poll() is None:close(process.pid)
            try:exitcode=process.wait(timeout=60)
            except subprocess.TimeoutExpired:
                close(process.pid)
                exitcode=process.wait(timeout=40)
            if (prefs/'GEngine.log').exists():shutil.copyfile(prefs/'GEngine.log',out/'GEngine.log')
            write(out/'finish.json',dict(end=time.time(),exit=exitcode,space=shutil.disk_usage(L).free))
            print(label,'exit',exitcode,flush=True)
    assert exitcode==0
    if series:assert standard_series(view,series)==(path,scene,stamp)
    assert check(path,'Temple' if key=='Temple' else 'Showcase')
    txt=(out/'GEngine.log').read_text(errors='replace')
    assert 'Directional lightmap bound '+str({'Temple':1040,'Sponza':401,'Bistro':127}[key])+' static draws' in txt
    assert 'allocation refusals 0' in txt and 'fallback=1' not in txt
    if (out/'dispatch.json').exists():
        a,b=map(int,(table/'directory.txt').read_text().splitlines()[0].split())
        assert f'Cutout dispatch checked valid=true entries={a} triangles={b}' in txt
        assert (out/'cutout-observations.csv').stat().st_size>0
    with (out/'gpu-memory.csv').open() as f:gpu=list(csv.DictReader(f))[-1]
    assert gpu['liveAtExit']=='0' and gpu['refusals']=='0',gpu
def pull(out,process,name,signals=False):
    target=out/name
    target.mkdir()
    req=out/'delivery.request'
    req.touch(exist_ok=False)
    waitFor(lambda:not req.exists(),18,process)
    time.sleep(.1)
    for f in ['resolved.fp16','delivery.csv']+(['signals.raw'] if signals else []):
        (out/f).rename(target/f)
    with (target/'delivery.csv').open() as f:rows=list(csv.DictReader(f))
    active=[r for r in rows if int(r['first'])>=0]
    assert all(r['first']==r['firstGPU'] and r['table']==r['wantedTable'] and r['atlas']==r['wantedAtlas'] and r['linked']=='1' for r in active)
    if active and 'coefficientBuffer' in active[0]:
        names=['trialBuffer','coefficientBuffer']
        if 'regionBuffer' in active[0]:names.append('regionBuffer')
        bound={tuple(int(r[k]) for k in names) for r in active}
        assert len(bound)==1
        values=next(iter(bound))
        if any(int(r['trialMode']) for r in active):assert all(values) and len(set(values))==len(names)
    a=hdr(target/'resolved.fp16')
    if signals:
        n=int.from_bytes((target/'signals.raw').read_bytes()[:4],'little')
        assert 0<n<=16384,n
    write(target/'capture.json',dict(utc=time.time(),hdr=sha(target/'resolved.fp16'),mean=float((a@Y).mean()),mapped=len(active),rows=len(rows),
              modes=sorted(set(r['trialMode'] for r in active)),buffers=sorted(set(r['trialBuffer'] for r in active))))
    print(name,'mapped',len(active),len(rows),round(float((a@Y).mean()),6),flush=True)
def direct(build,view,label,control):
    with session(build,R/'observed.frag',view,label,signals=True,control=control) as (out,process):
        pull(out,process,'image',True)
if __name__=='__main__':
    for item in sys.argv[2:]:
        view,label,mode=item.split('/')
        direct(sys.argv[1],view,label,mode=='base')
