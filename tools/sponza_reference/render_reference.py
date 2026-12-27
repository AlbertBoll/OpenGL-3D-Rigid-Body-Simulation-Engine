"""Supervise independent Cycles stills. Preserve completed EXRs across interruptions."""
import ctypes as ct
from ctypes import wintypes
import subprocess
import sys
import tempfile
import time
from pathlib import Path
import psutil
from common import (GIB, HERE, NIGHT, OUT, PROJECT, ROOT, SRC, STAGE, board, build, check_files,
                    inputs, os, read, require, room, runner, sha, write)
from views import cameras, REFERENCES


def limit_child(process,allowed):
    # Limit only our CPU renderer's resident pages. The full-resolution texture
    # working set can use committed backing store. No user process is adjusted.
    kernel=ct.WinDLL('kernel32',use_last_error=True)
    read_cap=kernel.GetProcessWorkingSetSizeEx
    write_cap=kernel.SetProcessWorkingSetSizeEx
    size=ct.c_size_t
    read_cap.argtypes=[wintypes.HANDLE,ct.POINTER(size),ct.POINTER(size),ct.POINTER(wintypes.DWORD)]
    write_cap.argtypes=[wintypes.HANDLE,size,size,wintypes.DWORD]
    h=wintypes.HANDLE(int(process._handle))
    def query():
        lo,hi,flags=size(),size(),wintypes.DWORD()
        if not read_cap(h,ct.byref(lo),ct.byref(hi),ct.byref(flags)):
            raise ct.WinError(ct.get_last_error())
        return dict(lo=lo.value,hi=hi.value,flags=flags.value)
    before=query()
    maximum=allowed//65536*65536
    if before['flags']&4:
        maximum=min(maximum,before['hi'])
    if not write_cap(h,before['lo'],maximum,4): # QUOTA_LIMITS_HARDWS_MAX_ENABLE
        raise ct.WinError(ct.get_last_error())
    after=query()
    require(after['hi']<=maximum and after['flags']&4,'Working set ceiling unavailable')
    return dict(before=before,after=after)


def retained(key):
    hits=[]
    for file in OUT.glob('cycles-*/'+key+'.json'):
        report=read(file)
        folder=file.parent
        stamp=read(folder/'source.json')
        require(stamp['files']==read(SRC/'domain/inventory.json')['inputs'] and
                report['exr']==sha(file.with_suffix('.exr')) and report['raw']==sha(file.with_suffix('.rgb'))
                and report['shot']['key']==key,
                'Reference changed')
        hits.append(file)
    require(len(hits)<=1, 'Ambiguous reference')
    return hits[0] if hits else None


def render():
    c=inputs()
    inventory=SRC/'domain/inventory.json'
    registration=cameras()
    shots=[registration[str(i)] for i in REFERENCES]
    missing=[s for s in shots if not retained(s['key'])]
    if not missing:
        print('All registered references exist')
        return
    prior=read(STAGE/'paged93/indoor01/entry.json')
    blender=build.engine().parent.parent/'blender.exe'
    snap=ROOT/'tools/irradiance_bake/snapshot.py'
    driver=HERE/'cycles_native.py'
    require(all(sha(f)==prior['identities'][f.as_posix()] for f in [blender,snap]), 'Blender or translator drift')
    checks=0
    while True:
        require(not any((p.info['name'] or '').lower().startswith(('resident','blender','gengineeditor','worker.exe'))
                        for p in psutil.process_iter(['name'])), 'Conflicting workload')
        first=board()
        cap=runner.capacity(OUT)
        require(first['freeMiB']>=3300 and room(OUT,4*GIB)>32*GIB,'Reference entry guard')
        if cap['available']>5.5*GIB and cap['commitFree']>14*GIB:
            print('CPU reference admission',cap,first,flush=True)
            break
        if checks%12==0:
            print('Waiting for reference memory',cap,flush=True)
        checks+=1
        time.sleep(10)
    out=Path(tempfile.mkdtemp(prefix='cycles-',dir=OUT))
    env={k:v for k,v in build.environment(out).items() if not k.upper().startswith(('BLENDER_','PYTHON'))}
    for key in ['USERPROFILE','APPDATA','LOCALAPPDATA','TEMP','TMP','BLENDER_USER_CONFIG',
                'BLENDER_USER_SCRIPTS','BLENDER_USER_DATAFILES']:
        path=out/key
        path.mkdir()
        require(path.resolve()==path,'Redirected Blender path')
        env[key]=str(path)
    env['PYTHONDONTWRITEBYTECODE']='1'
    args=[str(blender),'--background','--factory-startup','--disable-autoexec','-t','12',
          '--python-exit-code','31','--python',str(driver),'--',str(out)]
    write(out/'job.json',dict(project=str(PROJECT/'GEngine Showcase.geproject'),inventory=str(inventory),spp=256,
          shots=missing,entry=cap,device=first,source=c['domain'],command=args,
          inputs={str(f):sha(f) for f in [driver,snap,blender,Path(__file__),inventory]}))
    begin=time.monotonic()
    minimum=cap.copy()
    minimum['device']=first['freeMiB']
    peak=dict(rss=0,private=0)
    stop=None
    with (out/'background.log').open('xb') as f:
        proc=subprocess.Popen(args,env=env,cwd=out,stdout=f,stderr=subprocess.STDOUT,
                              creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        print('Cycles',out,proc.pid,flush=True)
        try:
            limits=limit_child(proc,cap['available']-(1280<<20))
            write(out/'working-set.json',limits)
            print('Child memory limit',limits,flush=True)
            obs=psutil.Process(proc.pid)
            step=0
            while proc.poll() is None:
                try:
                    mem=obs.memory_info()
                    peak['rss']=max(peak['rss'],mem.peak_wset)
                    peak['private']=max(peak['private'],mem.private)
                except psutil.NoSuchProcess:
                    break
                current=runner.capacity(out)
                if step%8==0:
                    current['device']=board()['freeMiB']
                for k,v in current.items():
                    minimum[k]=min(minimum[k],v)
                if (min(minimum['available'],minimum['commitFree'])<600<<20 or minimum['disk']<24*GIB or
                    minimum['device']<1260):
                    stop='Resource guard'
                    break
                step+=1
                time.sleep(.5)
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait()
            summary=dict(code=proc.returncode,stop=stop,elapsed=time.monotonic()-begin,minimum=minimum,peak=peak)
            write(out/'exit.json',summary)
            print(summary,flush=True)
    print((out/'background.log').read_text(errors='replace')[-1450:])
    require(not stop and proc.returncode==0 and all(retained(s['key']) for s in shots) and c==inputs(),
            'Cycles validation incomplete')


if __name__=='__main__':
    render()
