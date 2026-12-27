"""Guarded CPU-only Cycles observations. No installation, scene saves or edits to the references."""
import subprocess, re
from gameplay import *
sys.path.insert(0,str(ROOT/'tools/sponza_reference'))
from render_reference import limit_child, runner, board, build

def run(label,job,source):
    check(job in ['law','pair','reference','bounce','rooms'],'Job')
    out=fresh(label)
    exe=BLENDER/'blender.exe'
    entry=LOG/'unified-showcase/stage3c/paged93/indoor01/entry.json'
    pin(exe,read(entry)['identities'][exe.as_posix()])
    script=HERE/'cycles.py'
    check(not any((p.info['name'] or '').lower().startswith(('blender','gengineeditor','resident','worker.exe'))
            for p in psutil.process_iter(['name'])),'Conflicting graphics workload')
    cap=runner.capacity(out)
    gpu=board()
    check(gpu['freeMiB']>=3300 and cap['disk']>40*GiB and
            cap['available']>(6 if job=='reference' else 5.5)*GiB and cap['commitFree']>18*GiB,(cap,gpu))
    env={k:v for k,v in build.environment(out).items() if not k.upper().startswith(('BLENDER_','PYTHON','GENGINE_'))}
    for k in ('USERPROFILE','APPDATA','LOCALAPPDATA','TEMP','TMP','BLENDER_USER_CONFIG','BLENDER_USER_SCRIPTS','BLENDER_USER_DATAFILES'):
        p=out/k
        p.mkdir()
        env[k]=str(p)
    env['PYTHONDONTWRITEBYTECODE']='1'
    input_json=WORK/source/'fixtures.json'
    check(input_json.resolve().is_relative_to(WORK),'Fixture record')
    cmd=[str(exe),'--background','--factory-startup','--disable-autoexec','-t','10',
         '--python-exit-code','31','--python',str(script),'--',str(out),job,str(input_json)]
    pins={str(p):sha(p) for p in [exe,script,HERE/'offline.py',input_json]}
    if job in ('bounce','rooms'):
        for p in [HERE/'bounce.py',HERE/'sites.py',HERE.parent/'directional_lightmap/angular.py',
                  HERE.parent/'irradiance_bake/transport.py']:pins[str(p)]=sha(p)
    put(out/'job.json',dict(entry=cap,gpu=gpu,pins=pins,cmd=cmd))
    print('Starting',label,cap,gpu,flush=True)
    start=time.monotonic()
    low=dict(cap,device=gpu['freeMiB'])
    peak=dict(rss=0,private=0)
    samples=0
    with (out/'console.log').open('xb') as stream:
        proc=subprocess.Popen(cmd,cwd=out,env=env,stdout=stream,stderr=subprocess.STDOUT,
               creationflags=subprocess.CREATE_NO_WINDOW|subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        try:
            leave_mib=2000 if job in ('reference','bounce','rooms') else 1280
            put(out/'memory.json',limit_child(proc,cap['available']-(leave_mib<<20)))
            obj=psutil.Process(proc.pid)
            while proc.poll() is None:
                try:
                    mem=obj.memory_info()
                    peak['rss']=max(peak['rss'],mem.peak_wset)
                    peak['private']=max(peak['private'],mem.private)
                except psutil.NoSuchProcess:break
                current=runner.capacity(out)
                if samples%8==0:current['device']=board()['freeMiB']
                for k,v in current.items():low[k]=min(low[k],v)
                check(min(low['available'],low['commitFree'])>600<<20 and low['disk']>35*GiB
                      and low['device']>1260,'Headroom guard')
                samples+=1
                try: proc.wait(timeout=.45)
                except subprocess.TimeoutExpired:pass
        finally:
            if proc.poll() is None:proc.terminate()
            proc.wait()
            result=dict(code=proc.returncode,seconds=time.monotonic()-start,samples=samples,minimum=low,peak=peak)
            put(out/'cost.json',result)
            print(result,flush=True)
    print((out/'console.log').read_text(errors='replace')[-1100:])
    check(proc.returncode==0,'Incomplete job')
    for path,h in pins.items():pin(Path(path),h)

if __name__=='__main__':run(*sys.argv[1:])
