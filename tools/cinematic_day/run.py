"""Private, bounded Day builds and measurements. Never changes global preferences."""
from pathlib import Path
from datetime import datetime, timezone
import os, sys, time, subprocess, psutil, re, json
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
OUT=ROOT/'logs/pre_editor/cinematic-day'
sys.path.insert(0,str(HERE.parent/'sponza_reference'))
from render_reference import limit_child, runner, board, build, sha, require, GIB, read, write

def launch(name,mode,options):
    require(re.fullmatch('[a-z0-9-]+',name) and OUT==OUT.resolve(),'Unsafe output')
    out=OUT/name
    require(not out.exists(),'Choose a new run')
    blender=mode in ('units','panels','solve','near','compare')
    editor=mode=='editor'
    full=mode in ('solve','near')
    exe=build.engine().parent.parent/'blender.exe' if blender else Path(sys.executable)
    driver=HERE/(mode+'.py')
    cmd=[str(exe),'-B',str(driver),str(out),*options]
    if blender:
        require(sha(exe)==read(ROOT/'logs/pre_editor/unified-showcase/stage3c/paged93/indoor01/entry.json')['identities'][exe.as_posix()],'Blender revision')
        cmd=[str(exe),'--background','--factory-startup','--disable-autoexec','-t','12',
             '--python-exit-code','31','--python',str(driver),'--',str(out),*options]
    for i in range(121):
        require(not any((p.info['name'] or '').lower().startswith(('blender','gengineeditor','resident','worker.exe'))
                        for p in psutil.process_iter(['name'])),'Conflicting workload')
        cap=runner.capacity(OUT)
        gpu=board()
        require(cap['disk']>40*GIB and gpu['freeMiB']>=(7300 if editor else 7000 if full else 3300),'Disk or device admission')
        if cap['available']>(6 if full else 5.5 if blender else 4.21)*GIB and cap['commitFree']>(18 if full else 14 if blender else 4.21)*GIB:break
        if i%6==0:print('Waiting for headroom',cap,flush=True)
        time.sleep(10)
    else:raise RuntimeError('Headroom')
    out.mkdir()
    env={k:v for k,v in build.environment(out).items() if not k.upper().startswith(('BLENDER_','PYTHON','GENGINE_'))}
    for k in ('USERPROFILE','APPDATA','LOCALAPPDATA','TEMP','TMP','BLENDER_USER_CONFIG','BLENDER_USER_SCRIPTS','BLENDER_USER_DATAFILES'):
        folder=out/k
        folder.mkdir()
        env[k]=str(folder)
    env['PYTHONDONTWRITEBYTECODE']='1'
    env['CUDA_CACHE_PATH']=str(OUT/'cuda-cache')
    env['OPTIX_CACHE_PATH']=str(OUT/'optix-cache')
    if mode=='tool':
        from native import command
        exe,cmd=command(out,options)
        driver=exe
    initial=sha(driver)
    write(out/'job.json',dict(time=datetime.now(timezone.utc).isoformat(),entry=cap,gpu=gpu,exe=sha(exe),
                              launcher=sha(Path(__file__)),driver=initial,cmd=cmd))
    print('Starting',name,cap,gpu,flush=True)
    start=time.monotonic()
    low=dict(cap,device=gpu['freeMiB'])
    peak=dict(rss=0,private=0)
    samples=0
    stop=None
    with (out/'console.log').open('xb') as fp:
        proc=subprocess.Popen(cmd,cwd=ROOT if mode in ("structure","encode_day","assemble","concentrated") else out,env=env,stdout=fp,stderr=subprocess.STDOUT,
            creationflags=subprocess.CREATE_NO_WINDOW|(0 if editor else subprocess.BELOW_NORMAL_PRIORITY_CLASS))
        try:
            if blender:write(out/'memory.json',limit_child(proc,cap['available']-((2230 if full else 1280)<<20)))
            obj=psutil.Process(proc.pid)
            while proc.poll() is None:
                try:
                    mem=obj.memory_info()
                    peak['rss']=max(peak['rss'],mem.peak_wset)
                    peak['private']=max(peak['private'],mem.private)
                except psutil.NoSuchProcess:break
                current=runner.capacity(out)
                if samples%(2 if full or editor else 8)==0:
                    current['device']=board()['freeMiB']
                for k,v in current.items():low[k]=min(low[k],v)
                if min(low['available'],low['commitFree'])<600<<20 or low['disk']<35*GIB or low['device']<1260:
                    stop='Headroom guard'
                    break
                samples+=1
                try:proc.wait(timeout=.45)
                except subprocess.TimeoutExpired:pass
        finally:
            if proc.poll() is None:proc.terminate()
            proc.wait()
            result=dict(code=proc.returncode,stop=stop,seconds=time.monotonic()-start,samples=samples,minimum=low,peak=peak)
            write(out/'cost.json',result)
            print(result,flush=True)
    print((out/'console.log').read_text(errors='replace')[-1300:])
    require(proc.returncode==0 and stop is None and sha(driver)==initial,'Run incomplete')

if __name__=='__main__':launch(sys.argv[1],sys.argv[2],sys.argv[3:])
