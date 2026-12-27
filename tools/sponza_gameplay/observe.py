"""Unmodified Release Editor entry. Guard the interactive measurement through clean shutdown."""
import subprocess, threading, ctypes, traceback
from gameplay import *
sys.path.insert(0,str(ROOT/'tools'))
from rbs_editor_capture import window_for, user, capture_visible_client
sys.path.insert(0,str(ROOT/'tools/sponza_reference'))
from render_reference import runner, board

PROFILE=Path(os.environ['LOCALAPPDATA'])/'GEngine/Editor'
PROJECT=SHOW/'GEngine Showcase.geproject'
PREFS=['display.txt','imgui.ini','scene-views-c1a04ce5d1a40001.txt','recent-projects.txt','ui-scale.txt']
def other():
    return [p.pid for p in psutil.process_iter(['name']) if (p.info['name'] or '').lower().startswith(
        ('gengineeditor','blender','resident','worker.exe'))]

def swap(p,data,expected):
    check(p.resolve()==p and p.stat().st_nlink==1 and p.parent==PROFILE and p.name in PREFS
          and p.read_bytes()==expected,('Preferences drift',p))
    temp=PROFILE/('night-g1-'+str(time.time_ns())+'.tmp')
    with temp.open('xb') as f:f.write(data)
    os.replace(temp,p)
    check(p.read_bytes()==data,p)

def qpc():
    v=ctypes.c_longlong()
    check(ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(v)),'QPC')
    return v.value

def session(label,manifest,build):
    out=fresh(label)
    check(not other(),'Conflicting process')
    before=read(WORK/'baseline.json')['paths']
    for p in (PROJECT,PROJECT.with_suffix('.geproject.editor.json')):pin(p,before[str(p)])
    for rel,h in read(WORK/manifest/'manifest.json')['files'].items():pin(SHOW/rel,h)
    for rel,h in read(WORK/build/'products.json').items():pin(ROOT/rel,h)
    for rel,h in read(WORK/build/'input.json')['sources'].items():pin(ROOT/rel,h)
    log=PROFILE/'GEngine.log'
    files=[PROFILE/name for name in PREFS]+[log]
    check(all(p.resolve()==p and p.stat().st_nlink==1 for p in files),'Profile safety')
    original={p:p.read_bytes() for p in files}
    for p,b in original.items():put(out/'before'/p.name,b)
    display=PROFILE/'display.txt'
    lines=original[display].splitlines(keepends=True)
    check(len(lines)>=5 and lines[0].startswith(b'1 '),'Display settings')
    lines[:3]=[b'1 0 0 0 1\r\n',b'0 0 0 0 0 0 27\r\n',b'0 0\r\n']
    measurement=b''.join(lines)
    put(out/'uncapped.txt',measurement)
    cap=runner.capacity(out)
    gpu=board()
    check(gpu['freeMiB']>=7300 and cap['disk']>40*GiB and min(cap['available'],cap['commitFree'])>4520749868,(cap,gpu))
    args=[str(EDITOR),'--project',str(PROJECT)]
    sampler=['nvidia-smi','--query-gpu=timestamp,memory.used,memory.free,clocks.gr,temperature.gpu,utilization.gpu,power.draw',
             '--format=csv,noheader,nounits','-lms','75']
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('GE43_','GENGINE','JPH_'))}
    options=dict(GENGINE_PASS_TIMING_OUTPUT=str(out),GENGINE_STUDY_FRAME_CLOCK='1',
                 GENGINE_REVIEW_LOADING_TRACE=str(out/'opening.csv'))
    env.update(options)
    latest=[gpu['freeMiB'],gpu['freeMiB'],time.monotonic()]
    def monitor():
        with (out/'gpu.csv').open('xb') as file:
            for b in sensor.stdout:
                items=b.split(b',')
                if len(items)!=7:continue
                free=int(items[2])
                latest[:]=[free,min(free,latest[1]),time.monotonic()]
                file.write(str(qpc()).encode()+b','+b)
                file.flush()
    app=None
    sensor=None
    low=cap.copy()
    peak_rss=0
    clean=False
    status='Startup'
    start=time.monotonic()
    put(out/'plan.json',dict(exe=sha(EDITOR),args=args,flags=options,profile=str(PROFILE),board=gpu,capacity=cap,
        manifest=manifest,build=build,source=sha(HERE/'observe.py'),sampler=sampler))
    print('Entry',cap,gpu,flush=True)
    swap(display,measurement,original[display])
    try:
        with (out/'console.log').open('xb') as stream,(out/'host.csv').open('x') as trace:
            sensor=subprocess.Popen(sampler,stdout=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
            watch=threading.Thread(target=monitor,daemon=True)
            watch.start()
            app=subprocess.Popen(args,env=env,cwd=out,stdout=stream,stderr=subprocess.STDOUT,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
            proc=psutil.Process(app.pid)
            put(out/'start.json',dict(pid=app.pid,created=proc.create_time(),qpc=qpc(),exec=proc.exe(),cwd=proc.cwd()))
            trace.write('qpc,rss,available,commitFree,disk,device\n')
            status='Running'
            loaded=False
            closing=None
            while app.poll() is None:
                try:mem=proc.memory_info()
                except psutil.NoSuchProcess:break
                peak_rss=max(peak_rss,mem.peak_wset)
                now=time.monotonic()
                cur=runner.capacity(out)
                for k,v in cur.items():low[k]=min(low[k],v)
                trace.write(f"{qpc()},{mem.rss},{cur['available']},{cur['commitFree']},{cur['disk']},{latest[0]}\n")
                trace.flush()
                check(cur['disk']>35*GiB and min(cur['available'],cur['commitFree'])>600<<20 and
                      latest[1]>=1260 and sensor.poll() is None and watch.is_alive() and now-latest[2]<3,'Headroom or sensor guard')
                if not loaded and now-start>4:
                    logtext=log.read_bytes().removeprefix(original[log]).decode(errors='replace')
                    if 'Scene presented' in logtext and 'Project viewport' in logtext:
                        check('Untitled Sandbox' in logtext and 'swap interval 0, FPS limit 0' in logtext,logtext[-700:])
                        paths=[x.path for x in proc.memory_maps() if x.path.lower().endswith(('.dll','.exe'))]
                        put(out/'startup.json',dict(qpc=qpc(),modules=paths))
                        hwnd=window_for(app.pid)
                        if hwnd and user.GetForegroundWindow()==hwnd:
                            capture_visible_client(hwnd,out/'sandbox.png',settle=False)
                        print('Presented Sandbox',hwnd,logtext[-440:],flush=True)
                        loaded=True
                if not closing and ((out/'finish').exists() or now-start>900):
                    closing=now
                    hwnd=window_for(app.pid)
                    check(hwnd and user.IsWindowEnabled(hwnd),'Editor window unavailable')
                    user.PostMessageW(hwnd,0x10,0,0)
                check(not closing or now-closing<25,'Close pending')
                try:app.wait(timeout=.125)
                except subprocess.TimeoutExpired:pass
            app.wait(timeout=5)
            clean=app.returncode==0
            status='Exited'
    except Exception:
        status=traceback.format_exc()
        print(status,flush=True)
    finally:
        if app and app.poll() is None:
            hwnd=window_for(app.pid)
            if hwnd:user.PostMessageW(hwnd,0x10,0,0)
            try:app.wait(timeout=5 if latest[1]>=1260 else 1)
            except subprocess.TimeoutExpired:
                # Terminate only this guarded session on a headroom loss.
                if latest[1]<1260 or low['disk']<=35*GiB or min(low['available'],low['commitFree'])<=600<<20:
                    app.terminate()
                app.wait()
        if sensor:
            if sensor.poll() is None:sensor.terminate()
            sensor.wait()
            watch.join(timeout=2)
        after={p:p.read_bytes() for p in files}
        for p,b in after.items():put(out/'after'/p.name,b)
        check(not other(),'Another Editor is using preferences')
        # Preserve both versions. Never restore over an intervening change or
        # a shared file. Editor settings are saved at shutdown, including layout.
        for p in files:
            if p==log or after[p]==original[p]:continue
            if p==display:check(after[p].splitlines()[0].split()==measurement.splitlines()[0].split(),'Display changed externally')
            swap(p,original[p],after[p])
        for name in PREFS:check((PROFILE/name).read_bytes()==original[PROFILE/name],name)
        result=dict(seconds=time.monotonic()-start,code=app.returncode if app else None,status=status,clean=clean,
            peakRss=peak_rss,minimum=low,minFreeMiB=latest[1],preferencesRestored=True)
        put(out/'cost.json',result)
        print(result,flush=True)
    check(clean and loaded,'Editor exit or startup failed')
    for p in (PROJECT,PROJECT.with_suffix('.geproject.editor.json')):pin(p,before[str(p)])
    for rel,h in read(WORK/manifest/'manifest.json')['files'].items():pin(SHOW/rel,h)

if __name__=='__main__':session(*sys.argv[1:])
