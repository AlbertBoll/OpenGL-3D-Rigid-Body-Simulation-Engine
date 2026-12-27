"""Drive only the monitored stock Release x64 Editor. Use G1's own window driver and clocks."""
import sys,os,ctypes,csv,hashlib,shutil,json,time
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent))
import gameplay as g
G1=g.WORK
W=G1.parent/'gameplay-g2'
g.WORK=W
from gameplay import read,sha,pin,put,check,psutil,ROOT,SHOW,SCENE,EDITOR,GiB,np
import timing,drive,observe
from PIL import Image
from observe import PROFILE,PROJECT,PREFS,swap,user,qpc,window_for
G1editor=G1/'finalEditor'
VIEWS={'Moon Court':'court','Silk Arcade':'silk','Lion relief':'lion','Floor lanterns':'floor',
       'Hanging lanterns':'hanging','Grazing paving':'grazing'}
assert __debug__ and ROOT==Path('C:/dev/GEngine-pre-editor') and observe.WORK==drive.WORK==timing.WORK==W
assert all(Path(m.__file__).parent==g.HERE for m in (g,timing,drive,observe))
assert W.resolve()==W
def stage(label,installation,build):
    check(label.startswith('editor') and label.isalnum() and not (W/label).exists(),'Fresh session')
    check(installation.startswith('install') and installation.isalnum() and build.startswith('build') and build.isalnum(),'Checkpoint')
    check(not observe.other(),'Another session is running')
    pin(W/installation/'manifest.json',read(W/installation/'installed.json')['identity'])
    pin(SHOW/SCENE,read(W/installation/'installed.json')['current'])
    pin(EDITOR,read(W/build/'result.json')['editor'])
    old=read(G1/'baseline.json')['paths']
    keys={str(p):old[str(p)] for p in (PROJECT,PROJECT.with_suffix('.geproject.editor.json'))}
    for k,h in keys.items():pin(Path(k),h)
    assert read(PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox']
    if not (W/'baseline.json').exists():put(W/'baseline.json',dict(paths=keys,source=sha(G1/'baseline.json')))
    assert read(W/'baseline.json')['paths']==keys
    for n in ('Bistro Day','Bistro Night','Sponza Day Cinematic'):
        p=SHOW/SCENE.with_name(n+'.gescene')
        pin(p,old[str(p)])
    # The owner can re-dock and navigate between G1 and G2. Use the measured
    # viewport arrangement just for this comparison. Keep the owner's bytes
    # in a separate, immutable directory outside the diagnostic preferences.
    save=W/(label+'-profile')
    save.mkdir()
    paths=[PROFILE/n for n in PREFS]
    assert all(p.resolve()==p and p.stat().st_nlink==1 for p in paths)
    initial={p:p.read_bytes() for p in paths}
    for p,b in initial.items():put(save/p.name,b)
    assert initial[PROFILE/'ui-scale.txt']==(G1editor/'before/ui-scale.txt').read_bytes()
    target={PROFILE/n:(G1editor/'before'/n).read_bytes() for n in ('imgui.ini','scene-views-c1a04ce5d1a40001.txt')}
    assert b'1920 1080' in target[PROFILE/'scene-views-c1a04ce5d1a40001.txt']
    put(save/'launch.json',dict(inputs={str(p):sha(p) for p in [HERE/'ordinary.py',g.HERE/'drive.py',g.HERE/'observe.py',
           g.HERE/'timing.py',g.HERE/'gameplay.py',W/build/'result.json',W/installation/'manifest.json']},
           prefs={p.name:sha(p) for p in paths},layout={p.name:g.digest(b) for p,b in target.items()}))
    temporary={}
    try:
        for p,b in target.items():
            if initial[p]!=b:
                swap(p,b,initial[p])
                temporary[p]=b
        observe.session(label,installation,build)
    finally:
        check(not observe.other(),'Settings in use')
        for p,b in temporary.items():
            if p.read_bytes()==initial[p]:continue
            swap(p,initial[p],b)
        for p in paths:assert initial[p]==p.read_bytes()
        put(save/'restored.json',{p.name:sha(p) for p in paths})
        print('Owner preferences verified',flush=True)

def process(out):
    assert out.resolve()==out and out.parent==W and not (out/'cost.json').exists()
    doc=read(out/'start.json')
    app=psutil.Process(doc['pid'])
    assert app.create_time()==doc['created'] and Path(app.exe())==EDITOR and app.cmdline()==read(out/'plan.json')['args']
    win=window_for(app.pid)
    assert win and user.IsWindowEnabled(win)
    return app,win

def free(out):
    # Navigate the actual unapplied Free View. Keep screenshots out of the
    # timing interval. Movement is user input, not a forced camera matrix.
    assert not (out/'travel.json').exists()
    app,win=process(out)
    def focus():
        assert app.is_running() and user.GetForegroundWindow()==win and user.IsWindowEnabled(win)
    def key(k,down):user.keybd_event(k,user.MapVirtualKeyW(k,0),0 if down else 2,0)
    focus()
    drive.drive(out.name,'fly-start','tap','1919','231','wait','.7','hover','1225','665','wait','.5','shot','idle')
    focus()
    actions=[]
    held=False
    user.mouse_event(8,0,0,0,0)
    try:
        time.sleep(.35)
        start=time.perf_counter()
        begin=qpc()
        for i in range(144):
            focus()
            if i in (5,44,88,121):
                held=True
                key(87,True)
                actions.append(dict(action='W down',at=qpc()))
            if i in (9,48,92,125):
                key(87,False)
                held=False
                actions.append(dict(action='W up',at=qpc()))
            dx=1 if i<36 or i>=108 else -1
            user.mouse_event(1,dx,0,0,0)
            time.sleep(max(0.,start+(i+1)/36-time.perf_counter()))
        end=qpc()
        focus()
    finally:
        if held:key(87,False)
        user.mouse_event(16,0,0,0,0)
    actions.append(dict(window='moving',start=begin,end=end,events=144))
    put(out/'travel.json',dict(pid=app.pid,events=actions,method='Free View, RMB continuous arc and four short W inputs'))
    drive.drive(out.name,'fly-end','hover','627','60','wait','.7','shot','tap','2334','127','wait','.5')

def glint(out):
    # A small readback around the votive reflection. Excluded from all
    # timing windows, with independent still, yaw and return observations.
    app,win=process(out)
    assert not (out/'glint.json').exists()
    rect=drive.wt.RECT()
    assert user.GetClientRect(win,ctypes.byref(rect)) and (rect.right,rect.bottom)==(2560,1360)
    def focus():
        assert app.is_running() and user.GetForegroundWindow()==win
    def point(x,y):
        p=drive.wt.POINT(x,y)
        user.ClientToScreen(win,ctypes.byref(p))
        assert user.WindowFromPoint(p)==win
        return p.x,p.y
    area=(930,1135,1630,1309)
    first=point(*area[:2]);last=point(area[2]-1,area[3]-1)
    point(1280,1222)
    observations=[]
    def sample(pos,stage,save=False):
        focus()
        stamp=qpc()
        im=drive.ImageGrab.grab(bbox=(*first,last[0]+1,last[1]+1),all_screens=True).convert('RGB')
        focus()
        a=np.asarray(im,dtype='f')
        assert a.shape==(174,700,3)
        # Lower 90 rows exclude the metal foot. Show all measurements,
        # including any disappearance of the highlight.
        y=a[-90:]@[.2126,.7152,.0722]
        weights=np.maximum(0.,y-115.).sum(0)
        n=weights.sum()
        centre=float(weights@np.arange(700)/n)+area[0] if n else None
        observations.append(dict(dx=pos,stage=stage,qpc=stamp,stamp=g.digest(im.tobytes()),weight=float(n),
                                 centroid=centre,mean=float(y.mean()),p99=float(np.percentile(y,99))))
        if save:
            with (out/('glint-'+stage+'.png')).open('xb') as fp:im.save(fp,format='PNG')
        return a
    stationary={}
    def rest(dx,name):
        time.sleep(.55)
        a=sample(dx,name,True)
        time.sleep(.3)
        delta=abs(a-sample(dx,name+'-repeat'))
        stationary[name]=dict(mean=float(delta.mean()),maximum=float(delta.max()))
        return a
    a=rest(0,'start')
    with Image.open(out/'floor.png') as raw:
        assert float(abs(a-np.asarray(raw.convert('RGB'))[1135:1309,930:1630]).mean())<.5
    focus()
    user.SetCursorPos(*point(1225,665))
    time.sleep(.18)
    user.mouse_event(8,0,0,0,0)
    try:
        time.sleep(.2)
        pos=0
        for k in range(20):
            focus()
            step=2 if k<10 else -2
            user.mouse_event(1,step,0,0,0)
            pos+=step
            time.sleep(.105)
            sample(pos,'out' if k<10 else 'back')
            if k==9:rest(pos,'turned')
    finally:user.mouse_event(16,0,0,0,0)
    b=rest(0,'returned')
    put(out/'glint.json',dict(pid=app.pid,client=area,rows=90,cut=115,observations=observations,
            stationary=stationary,returnMAE=float(abs(a-b).mean()),method='Two-way mouse yaw on the piloted floor view'))

def logtext(out):
    now=(PROFILE/'GEngine.log').read_bytes()
    return now.removeprefix((out/'before/GEngine.log').read_bytes()).decode(errors='replace')

def capacity(out):
    board=observe.board()
    with (out/'host.csv').open() as f:h=list(csv.DictReader(f))
    with (out/'gpu.csv').open() as f:gpu=list(csv.reader(f))
    low=min([int(x[3]) for x in gpu[-18:] if len(x)==8]+[board['freeMiB']])
    print('Present board',board['freeMiB'],'recent minimum',low,'host',h[-1],flush=True)
    return low

def report(out):
    process(out)
    capacity(out)
    log=logtext(out)
    for line in [x for x in log.splitlines() if any(s in x for s in ('[error]','[critical]','[warning]','Scene presented','Active scene',
            'verified ','Opening scene','viewport ','Point depth ','lightmap bound','Loading phase','High Fidelity '))][-12:]:print(line)
    print(log[-395:])

def route(label,*steps):
    out=W/label
    assert label.startswith('editor') and label.isalnum()
    process(out)
    for name in steps:
        if name=='status':report(out)
        elif name=='travel':free(out)
        elif name=='glint':glint(out)
        elif name in ['scene-select','open','edit',*VIEWS.values(),'authoring','findlight','point27','empty','day-select','day','compat','close']:
            if name in VIEWS.values() or name=='edit':
                assert 'Scene presented project://Assets/Scenes/Showcase/Sponza Night Gameplay.gescene' in logtext(out)
            args=read(G1editor/(name+'.json'))['argv']
            if name=='scene-select':args=['focus',*args]
            if name in ('lion','floor','hanging','grazing'):args+=['idle']
            drive.drive(label,name,*args)
        elif name in ('bday','bnight'):
            # The Dec 19 switch tracker used 6464 MiB over its entry by
            # Night's heaviest frame and 6339 MiB above the Sandbox window.
            log=logtext(out)
            assert log.rsplit('Scene presented ',1)[-1].startswith('Untitled Sandbox')
            freeMiB=capacity(out)
            debit=6339 if name=='bnight' else 5167
            assert freeMiB-debit>1260+64
            put(out/(name+'-budget.json'),dict(sandbox=freeMiB,observed=debit,forecastFree=freeMiB-debit,
                reference=sha(W.parent/'unified-showcase/normal-editor/switch1/board.csv')))
            drive.drive(label,name,'double','948' if name=='bday' else '1124','1293','hover','434','457')
        else:raise ValueError(name)
        print('Observed',name,flush=True)
if __name__=='__main__':
    cmd,label,*args=sys.argv[1:]
    assert label.isalnum() and label.startswith('editor')
    if cmd=='start':stage(label,*args)
    elif cmd=='route':route(label,*args)
    elif cmd=='action':drive.drive(label,*args)
    elif cmd=='time':timing.summarize(W/label)
    else:raise ValueError(cmd)
