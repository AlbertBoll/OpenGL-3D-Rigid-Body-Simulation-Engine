"""Run the existing CPU scene translator and an independent headless OptiX reference."""
from paths import *
import subprocess,psutil,csv
if __name__=='__main__':
    tag,*args=sys.argv[1:]
    out=scratch(tag,4)
    script=here/'reference.py'
    tmp=out/'scratch'
    tmp.mkdir()
    cmd=[str(blender/'blender.exe'),'--background','--factory-startup','--disable-autoexec','--python-exit-code','10',
         '--python',str(script),'--',tag,*args]
    write(out/'launch.json',dict(cmd=cmd,script=sha(script),space=room()))
    t=time.time()
    with (out/'console.log').open('xb') as log,(out/'stats.csv').open('x',newline='') as stats:
        w=csv.writer(stats)
        w.writerow(['s','private','freeRAM','freeDisk','boardMiB','freeMiB'])
        proc=subprocess.Popen(cmd,env=env(tmp),cwd=tmp,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
        pp=psutil.Process(proc.pid)
        try:
            while proc.poll() is None:
                try:
                    data=subprocess.check_output(['nvidia-smi','--query-gpu=memory.used,memory.free','--format=csv,noheader,nounits'],creationflags=subprocess.CREATE_NO_WINDOW)
                    n,free=map(int,data.split(b','))
                    w.writerow([time.time()-t,pp.memory_info().private,psutil.virtual_memory().available,room(),n,free])
                    stats.flush()
                    if free<1024:raise RuntimeError(('reserve',n,free))
                    proc.wait(timeout=1)
                except subprocess.TimeoutExpired:pass
                except psutil.NoSuchProcess:break
        except BaseException:
            if proc.poll() is None:proc.terminate()
            raise
        rc=proc.wait()
    print(tag,rc,round(time.time()-t,1),(out/'console.log').read_text(errors='replace')[-1300:],flush=True)
    raise SystemExit(rc)
