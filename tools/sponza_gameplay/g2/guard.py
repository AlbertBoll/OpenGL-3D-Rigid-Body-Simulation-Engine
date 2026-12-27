"""One G2 job per directory. Retain launch, peak, completion and input identities."""
import json, os, re, sys, time, subprocess, psutil, threading, datetime
from pathlib import Path
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
W=ROOT/'logs/pre_editor/gameplay-g2'
DAY=W.parent/'cinematic-day'
sys.path.insert(0,str(ROOT/'tools/sponza_reference'))
from render_reference import limit_child, runner, board, build, sha, read, write, require, GIB
assert __debug__ and ROOT==Path('C:/dev/GEngine-pre-editor') and W.resolve()==W
M=1<<20
BLENDER=build.engine().parent.parent/'blender.exe'

def idle():
    return not any((p.info['name'] or '').lower().startswith(('blender','gengineeditor','worker.exe','resident'))
                   for p in psutil.process_iter(['name']))

def job(label,cmd,drivers=(),kind='layout',pending=0,before=None):
    assert re.fullmatch('[a-z0-9-]+',label)
    out=W/label
    assert out.resolve()==out and not out.exists()
    full=kind in ('solve','trial')
    blender=full or kind in ('triangulate','control')
    gpujob=full or kind=='admit'
    exe=Path(cmd[0])
    if blender:
        assert exe==BLENDER
        assert sha(exe)==read(W.parent/'unified-showcase/stage3c/paged93/indoor01/entry.json')['identities'][exe.as_posix()]
    pins={str(p):sha(p) for p in [Path(__file__),exe,*drivers]}
    for i in range(121):
        require(idle() and not (W/'halt').exists(),'Busy or halted')
        cap=runner.capacity(W)
        dev=board()
        require(cap['disk']>40*GIB+pending and dev['freeMiB']>=(7300 if kind=='admit' else 7000 if full else 3300),
                ('Admission',cap,dev,pending))
        if cap['available']>(6 if full else 5.5 if blender else 4.21)*GIB and cap['commitFree']>(18 if blender else 4.21)*GIB:break
        if i%6==0:print('Waiting for host',cap,flush=True)
        time.sleep(10)
    else:raise RuntimeError('Insufficient host room')
    out.mkdir()
    if before:before(out)
    env={k:v for k,v in build.environment(out).items() if not k.upper().startswith(('BLENDER_','PYTHON','GENGINE','GE43_','JPH_'))}
    for k in ('USERPROFILE','APPDATA','LOCALAPPDATA','TEMP','TMP','BLENDER_USER_CONFIG','BLENDER_USER_SCRIPTS','BLENDER_USER_DATAFILES'):
        p=out/k
        p.mkdir()
        env[k]=str(p)
    env.update(PYTHONDONTWRITEBYTECODE='1',CUDA_CACHE_PATH=str(W/'cuda-cache'),OPTIX_CACHE_PATH=str(W/'optix-cache'),
               OPENBLAS_NUM_THREADS='1',OMP_NUM_THREADS='1')
    args=list(map(str,cmd))
    write(out/'job.json',dict(cmd=args,kind=kind,entry=cap,gpu=dev,pending=pending,files=pins,
                              utc=datetime.datetime.now(datetime.timezone.utc).isoformat()))
    print('Starting',label,cap['disk'],dev['freeMiB'],flush=True)
    now=time.monotonic()
    low=dict(cap,device=dev['freeMiB'])
    samples=0
    peak=dict(rss=0,private=0)
    sensor=None
    stop=None
    latest=[now,0,0.]
    def monitor():
        with (out/'gpu.csv').open('xb') as f:
            for line in sensor.stdout:
                parts=line.split(b',')
                if len(parts)!=6:continue
                f.write(line)
                low['device']=min(low['device'],int(parts[2]))
                latest[:]=[time.monotonic(),latest[1]+1,max(latest[2],float(parts[3]))]
                if latest[1]%50==0:f.flush()
    with (out/'console.log').open('xb') as fp:
        if gpujob:
            sensor=subprocess.Popen(['nvidia-smi','--query-gpu=timestamp,memory.used,memory.free,temperature.gpu,utilization.gpu,power.draw',
                 '--format=csv,noheader,nounits','-lms','75' if kind=='admit' else '250'],
                 stdout=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
            watch=threading.Thread(target=monitor,daemon=True)
            watch.start()
        proc=None
        try:
            proc=subprocess.Popen(args,cwd=out,env=env,stdout=fp,stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS)
            if blender:write(out/'memory.json',limit_child(proc,cap['available']-((2230 if full else 1280)<<20)))
            obj=psutil.Process(proc.pid)
            while proc.poll() is None:
                try:
                    mem=obj.memory_info()
                    peak['rss']=max(peak['rss'],mem.peak_wset)
                    peak['private']=max(peak['private'],mem.private)
                except psutil.NoSuchProcess:break
                cur=runner.capacity(out)
                if not gpujob and samples%8==0:cur['device']=board()['freeMiB']
                for k,v in cur.items():low[k]=min(low[k],v)
                if min(low['available'],low['commitFree'])<=600*M or low['disk']<=35*GIB or low['device']<=1260:
                    stop='Running headroom guard'
                    break
                if sensor and (not watch.is_alive() or sensor.poll() is not None or time.monotonic()-latest[0]>=3):
                    stop='Board sensor lost'
                    break
                samples+=1
                try:proc.wait(timeout=.15 if gpujob else .45)
                except subprocess.TimeoutExpired:pass
        finally:
            if proc and proc.poll() is None:proc.terminate()
            if proc:proc.wait()
            if sensor:
                if sensor.poll() is None:sensor.terminate()
                sensor.wait()
                watch.join(2)
            cost=dict(code=proc.returncode if proc else None,stop=stop,seconds=time.monotonic()-now,
                      minimum=low,peak=peak,samples=samples,boardSamples=latest[1],maxTemp=latest[2])
            write(out/'cost.json',cost)
            print(label,cost['code'],round(cost['seconds'],1),'seconds',low['disk'],low['device'],stop,flush=True)
    if proc.returncode or stop:
        with (out/'console.log').open('rb') as f:
            f.seek(max(0,f.seek(0,2)-1600))
            print(f.read().decode(errors='replace'),flush=True)
        raise RuntimeError('Incomplete '+label)
    assert all(sha(Path(k))==h for k,h in pins.items())
    return cost

def blend(script,*args):
    return [BLENDER,'--background','--factory-startup','--disable-autoexec','-t','12',
            '--python-exit-code','31','--python',script,'--',*args]
