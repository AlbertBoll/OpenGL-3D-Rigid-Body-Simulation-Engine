"""Run the Editor with private settings and optional, separately built readback probe."""
from workspace import *
import csv,subprocess,ctypes as c,ctypes.wintypes as w,statistics
import numpy as np
from PIL import Image,ImageGrab
sys.path.insert(0,str(lab.parent/'gpu-residency'))
from device import Device
u=c.windll.user32
u.SetProcessDPIAware()
u.WindowFromPoint.restype=w.HWND
def window(pid):
    found=[]
    @c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
    def callback(h,_):
        a=w.DWORD()
        u.GetWindowThreadProcessId(h,c.byref(a))
        if a.value==pid and u.IsWindowVisible(h):
            b=w.RECT()
            u.GetClientRect(h,c.byref(b))
            if b.right>500 and b.bottom>300:found.append((b.right*b.bottom,h,b))
        return True
    u.EnumWindows(callback,0)
    return max(found,default=(0,0,None))[1:]
def capture(pid,out):
    h,b=window(pid)
    if not h:return
    p=w.POINT()
    u.ClientToScreen(h,c.byref(p))
    if all(u.WindowFromPoint(w.POINT(p.x+i,p.y+j))==h for i in range(10,b.right,48) for j in range(10,b.bottom,48)):
        ImageGrab.grab((p.x,p.y,p.x+b.right,p.y+b.bottom),all_screens=True).save(out/'editor.png')
def convert(out):
    for p in out.glob('*.rgba'):
        a=np.fromfile(p,'u1').reshape(1080,1920,4)[::-1,:,:3]
        frame=Image.fromarray(a)
        frame.save(p.with_suffix('.png'))
        frame.resize((960,540),Image.Resampling.LANCZOS).save(out/(p.stem+'-small.png'))
def measure(tag,mode,subject,cams='fit1',route='all',duration='15',maximize=False):
    # Each 1080p pose needs 8 bytes linear and 4 display per pixel, plus
    # the two PNGs. Reserve 40 MiB apiece, including the return frames.
    # Keep the 3 GiB launch margin or, for a long route on a warmed
    # profile, the full readback volume plus 2 GiB, whichever is larger.
    navigation=mode!='ordinary' and (lab/cams/'windows.json').is_file()
    comparison=mode!='ordinary' and read(lab/mode/'metadata.json').get('profile')=='compare'
    count=0 if mode=='ordinary' or navigation or comparison else (len(read(lab/cams/'poses.json'))+2 if route=='all' else len(route.split(',')))
    e,prefs=profile(True)
    doc=read(lab/subject/'record.json')
    project=Path(doc['project'])
    assert all(sha(p)==h for p,h in doc['hashes'].items())
    cache=prefs/'warm-project.txt'
    assert cache.resolve()==cache and prefs.is_relative_to(lab)
    warm=count and cache.is_file() and cache.read_text()==sha(project) and all(
        any((prefs/d).rglob(glob)) for d,glob in [('DerivedTextures-v1','*.gdt'),('DerivedMeshes-v1','*.gdm')])
    out=scratch(tag,max(3,(2 if warm else 3)+count*40/1024))
    trace=out/'opening.csv'
    e.update(GENGINE_REVIEW_LOADING_TRACE=str(trace),GENGINE_PASS_TIMING_OUTPUT=str(out),GENGINE_STUDY_FRAME_CLOCK='1')
    probe=mode!='ordinary'
    exe=lab/mode/'Release'/editor.relative_to(release) if probe else editor
    assert exe.resolve()==exe and (not probe or sha(exe)==read(lab/mode/'metadata.json')['exe'])
    if probe:
        data=read(lab/cams/'poses.json')
        if navigation:
            assert route=='all' and read(lab/mode/'metadata.json')['profile']=='navigate'
            names=list(data)
            shutil.copyfile(lab/cams/'windows.json',out/'windows.json')
        else:
            data['original']=data['cafe']
            data['return']=data['cafe']
            names=['original',*list(data)[:-2],'return'] if route=='all' else route.split(',')
        if comparison:
            earlier=lab/read(lab/mode/'metadata.json')['reference']
            assert earlier.parent==lab and earlier.resolve()==earlier
            assert all((earlier/(k+ext)).is_file() for k in names for ext in ('.fp16','.rgba'))
            assert sha(project)==read(earlier/'run.json')['config']
        with (out/'route.txt').open('x') as f:
            for name in names:
                cam=data[name]
                print(name,*cam['position'],*cam['rotationXYZW'],cam['fov'],file=f)
    frag=next((exe.parent.parent/'assets').rglob('pbr_cascade_shadow.frag'))
    cmd=[str(exe),'--project',str(project)]
    smi=['nvidia-smi','--query-gpu=timestamp,memory.used,memory.free,temperature.gpu,clocks.gr,power.draw,utilization.gpu','--format=csv,nounits']
    def used():
        return int(subprocess.check_output(smi,creationflags=subprocess.CREATE_NO_WINDOW).splitlines()[-1].split(b',')[1])
    startMB=used()
    print('Initial board use',startMB,flush=True)
    if startMB>2200:raise RuntimeError('competing workload')
    start=time.monotonic()
    with (out/'board.csv').open('xb') as board,(out/'console.log').open('xb') as log,(out/'cpu.csv').open('x',newline='') as stats:
        meter=Device()
        rec=csv.writer(stats)
        rec.writerow(('seconds','private','rss','peakRSS','peakPrivate','freeGiB','freeRAM'))
        sm=subprocess.Popen(smi+['-lms','150'],creationflags=subprocess.CREATE_NO_WINDOW,stdout=board)
        p=subprocess.Popen(cmd,cwd=out,env=e,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
        pp=psutil.Process(p.pid)
        write(out/'run.json',dict(cmd=cmd,mode=mode,pid=p.pid,exe=sha(exe),frag=sha(frag),config=sha(project),free=room(),initialMB=startMB))
        print('Started',p.pid,mode,subject,flush=True)
        ready=finish=None
        sized=False
        try:
            while p.poll() is None:
                t=time.monotonic()-start
                s=trace.read_text(errors='replace') if trace.exists() else ''
                if 'mark,refused-or-cancelled' in s or t>(max(300,float(duration)) if probe else 300):break
                if maximize and not sized:
                    hwnd,rect=window(p.pid)
                    if hwnd:
                        if not u.IsZoomed(hwnd):u.ShowWindowAsync(hwnd,3)
                        elif (rect.right,rect.bottom)==(2560,1360):
                            write(out/'maximized.json',dict(pid=p.pid,seconds=t,width=rect.right,height=rect.bottom))
                            sized=True
                    if not sized and 'mark,input-enabled' in s:
                        raise RuntimeError('Expected the same maximized Editor client before timing')
                if ready is None and 'mark,input-enabled' in s:
                    ready=t
                    print('Input',t,flush=True)
                if ready and (t-ready>float(duration) if not probe else (out/'complete.txt').exists()):
                    finish=t
                    if not navigation:capture(p.pid,out)
                    break
                try:
                    m=pp.memory_info()
                    rec.writerow([t,m.private,m.rss,m.peak_wset,m.peak_pagefile,room()/2**30,psutil.virtual_memory().available])
                    stats.flush()
                    meter.sample(p.pid,t)
                    if t>1:
                        with (out/'board.csv').open('rb') as check:
                            check.seek(max(0,os.fstat(check.fileno()).st_size-340))
                            pieces=check.read().splitlines()
                        if len(pieces)>1 and pieces[-1].count(b',')==6 and int(pieces[-1].split(b',')[2])<1024:raise RuntimeError('GPU reserve')
                    p.wait(timeout=.2)
                except subprocess.TimeoutExpired:pass
                except psutil.NoSuchProcess:break
        finally:
            if p.poll() is None:
                h,_=window(p.pid)
                if h:u.PostMessageW(h,0x10,0,0)
            sm.terminate();sm.wait();meter.finish(out/'wddm.csv')
            rc=p.wait(timeout=45)
            if (prefs/'GEngine.log').exists():shutil.copyfile(prefs/'GEngine.log',out/'GEngine.log')
            print('Exit',rc,'interactive',ready,'end',finish,flush=True)
            write(out/'exit.json',dict(rc=rc,ready=ready,end=finish))
    if rc or not finish:
        print((out/'console.log').read_text(errors='replace')[-950:])
        raise SystemExit(2)
    assert all(sha(p)==h for p,h in doc['hashes'].items())
    cache.write_text(sha(project))
    if probe:
        room(1+(count*14+1023)//1024)
        if not navigation and not comparison:convert(out)
        print((out/'observed.csv').read_text()[:650])
if __name__=='__main__':measure(*sys.argv[1:])
