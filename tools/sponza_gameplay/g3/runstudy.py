"""Single isolated Editor study, motor-free posed diagnostic. No changes saved."""
import csv,os,sys,time,subprocess,threading,psutil,shutil
from pathlib import Path
from diagnostic import W,ROOT,BIN,HERE,PROFILE,read,write,sha,guard
sys.path.insert(0,str(ROOT/'tools'))
from rbs_editor_capture import window_for,user
PROJECT=Path('C:/dev/GEngine-LocalProjects/GEngineShowcase/GEngine Showcase.geproject')
SCENE=PROJECT.parent/'Assets/Scenes/Showcase/Sponza Night Gameplay.gescene'
VIEWS=['Moon Court','Silk Arcade','Lion relief','Floor lanterns','Hanging lanterns','Grazing paving']
GiB=1<<30

def schedule(mode):
    names={e['name']:e['id'] for e in read(SCENE)['entities'] if 'camera' in e}
    rows=[]
    def add(view,action='view',shot=-1,offset=0):
        rows.append([len(rows),action,shot,names[VIEWS[view]] if view>=0 else '0',offset])
    if mode in ('all','compare','profile'):
        for v in range(6):
            for _ in range(105 if v<2 else 25):add(v)
            add(v,shot=v)
        for i in range(65):
            add(1,offset=min(i,64-i)*.004,shot={16:6,32:7,48:8,64:9}.get(i,-1))
    if mode in ('all','compare'):
        # Isolate the finite emitter on floor, grazing and an independent
        # view with the whole lantern above the viewport. No file edits.
        for v,k in [(-1,40),(3,44),(5,48)]:
            add(v,shot=k)
            add(v,'dark',k+1)
            add(v,'analytic',k+2)
            add(v,shot=k+3)
        add(5,'short',52)
        # A single-variable timing control, inside one load. Original
        # tile/depth assignment remains in force on every frame.
        for j in range(4):
            for i in range(58):add(0,'slabs' if j in (1,2) else 'view',shot=53+j if i==57 else -1)
        for i in range(161):
            add(5,offset=min(i,160-i)*.004,shot=60+i//10 if i%10==0 else -1)
    if mode in ('all','dynamic'):
        for _ in range(18):add(-1)
        # Reference, changes at fixed poses, same-frame response, then restore.
        for i,action in enumerate('view boxA casts clear casts boxB clear casts boxReturn red blue double pointMove unlit spot boxB clear casts spotMove restore source restore origin restore geometry restore'.split()):
            add(-1,action,10+i)
            for _ in range(3):add(-1)
    assert rows
    return ''.join(' '.join(map(str,r))+'\n' for r in rows)

def reuse(source,prefs):
    if not source:return
    assert source.startswith('study') and source.isalnum()
    prev=W/source
    assert (prev/'exit.json').is_file() and prev.resolve()==prev
    moved={}
    for key in ('DerivedMeshes-v1','DerivedTextures-v1'):
        old=prev/'prefs'/key
        new=prefs/key
        assert old.is_dir() and old.resolve()==old and not new.exists()
        assert new.resolve()==new and old.is_relative_to(W) and new.is_relative_to(W)
        entries=list(old.rglob('*'))
        assert entries and all(p.resolve()==p and (p.is_dir() or
            (p.is_file() and p.stat().st_nlink==1)) for p in entries)
        moved[key]=[len(entries),sum(p.stat().st_size for p in entries if p.is_file())]
        old.rename(new)
    write(prefs.parent/'cache.json',dict(previous=source,cache=moved))

def run(label,build,observer,mode,source=None,install='install03'):
    assert install.startswith('install') and install.isalnum()
    binding=W/install
    pin=read(binding/'installed.json')
    assert sha(binding/'manifest.json')==pin['identity']
    assert sha(PROJECT.parent/'Assets/Reflection Visibility/Sponza Night Gameplay.gerc')==pin['radiance']
    assert all(v.isalnum() and v.startswith(k) for v,k in [(label,'study'),(build,'build'),(observer,'observer')])
    out=W/label
    assert out.resolve()==out and not out.exists()
    assert guard.idle() and not any((p.info['name'] or '').lower()=='g3study.exe' for p in psutil.process_iter(['name']))
    assert sha(SCENE)==pin['current']
    for k,h in read(W/build/'products.json').items():assert sha(ROOT/k)==h,k
    for k,h in read(W/build/'changes.json')['sources'].items():assert sha(ROOT/k)==h,k
    exe=W/observer/'G3Study.exe'
    old=read(W/observer/'job.json')['files']
    for k,h in old.items():
        if Path(k).suffix.lower() in ('.lib','.obj','.inl','.cpp'):assert sha(Path(k))==h,k
    assert sha(exe)==read(W/observer/'built.json')[exe.name]
    assert sha(SCENE)==pin['current']
    cap=guard.runner.capacity(W)
    board=guard.board()
    assert cap['disk']>41*GiB and min(cap['available'],cap['commitFree'])>4.21*GiB and board['freeMiB']>=7300
    prefs=out/'prefs'
    if mode in ('dynamic','all'):
        # Reserve the observed transient plus margin for editing the scene.
        assert board['freeMiB']-(7742-1354)>1260+64
    prefs.mkdir(parents=True)
    reuse(source,prefs)
    for name in ('imgui.ini','ui-scale.txt','scene-views-c1a04ce5d1a40001.txt'):
        shutil.copyfile(PROFILE/name,prefs/name)
    shutil.copyfile(W.parent/'gameplay-g2/editor03/uncapped.txt',prefs/'display.txt')
    (out/'poses.txt').write_text(schedule(mode))
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('GENGINE','GE43_','JPH_'))}
    env.update(GENGINE_ASSET_ROOT=str(BIN/'assets'),GENGINE_PASS_TIMING_OUTPUT=str(out),GENGINE_STUDY_FRAME_CLOCK='1',
               GENGINE_REVIEW_LOADING_TRACE=str(out/'opening.csv'),GENGINE_STUDY_WORK_PROBE='1',
               PATH=str(BIN/'GEngineEditor')+os.pathsep+env['PATH'])
    sampler=['nvidia-smi','--query-gpu=timestamp,memory.used,memory.free,clocks.gr,temperature.gpu,utilization.gpu,power.draw',
             '--format=csv,noheader,nounits','-lms','75']
    current=[board['freeMiB'],board['freeMiB'],time.monotonic()]
    def monitor():
        with (out/'gpu.csv').open('xb') as f:
            for line in sensor.stdout:
                q=line.split(b',')
                if len(q)!=7:continue
                val=int(q[2])
                current[:]=[val,min(current[1],val),time.monotonic()]
                f.write(line);f.flush()
    args=[str(exe),'--project',str(PROJECT)]
    pins={str(p):sha(p) for p in [exe,PROJECT,PROJECT.with_suffix('.geproject.editor.json'),SCENE,
          W/build/'changes.json',out/'poses.txt',W/observer/'built.json',Path(__file__),
          BIN/'assets/Shaders/pbr_cascade_shadow.frag',binding/'manifest.json']}
    write(out/'start.json',dict(args=args,inputs=pins,build=build,mode=mode,board=board,capacity=cap))
    start=time.monotonic()
    print(label,cap,board,flush=True)
    app=closing=reason=None
    lowest=cap.copy()
    log=prefs/'GEngine.log'
    with (out/'console.log').open('xb') as f,(out/'room.csv').open('x') as records:
        sensor=subprocess.Popen(sampler,stdout=subprocess.PIPE,creationflags=subprocess.CREATE_NO_WINDOW)
        watch=threading.Thread(target=monitor,daemon=True)
        watch.start()
        try:
            app=subprocess.Popen(args,env=env,cwd=out,stdout=f,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            proc=psutil.Process(app.pid)
            while app.poll() is None:
                now=time.monotonic()
                c=guard.runner.capacity(out)
                for k,v in c.items():lowest[k]=min(lowest[k],v)
                records.write(f"{now},{c['available']},{c['commitFree']},{c['disk']},{current[0]}\n")
                records.flush()
                if min(c['available'],c['commitFree'])<600<<20 or c['disk']<=35*GiB or current[1]<=1260 or \
                   now-current[2]>3 or not watch.is_alive() or sensor.poll() is not None:
                    reason='Headroom or sensor guard';break
                if not closing:
                    msg=log.read_text(errors='replace')[-2800:] if log.exists() else ''
                    if (out/'failure.txt').exists():reason=(out/'failure.txt').read_text()
                    elif 'Opening stopped' in msg:reason=msg[-700:]
                    elif now-start>350:reason='Study timeout'
                    if reason or (out/'complete.txt').exists():
                        window=window_for(app.pid)
                        if window and user.IsWindowEnabled(window):user.PostMessageW(window,16,0,0)
                        closing=now
                elif now-closing>28:
                    reason=reason or 'Close timeout'
                    break
                try:app.wait(.1)
                except subprocess.TimeoutExpired:pass
        finally:
            if app and app.poll() is None:app.terminate();app.wait(20)
            if sensor.poll() is None:sensor.terminate()
            sensor.wait(10);watch.join(4)
            result=dict(code=app.returncode if app else None,reason=reason,seconds=time.monotonic()-start,
                        lowest=lowest,freeMiB=current[1],start=sha(out/'start.json'))
            write(out/'exit.json',result)
            print(result,flush=True)
    for k,h in pins.items():assert sha(Path(k))==h,k
    if reason or app.returncode or not (out/'complete.txt').is_file():
        if log.exists():print(log.read_text(errors='replace')[-1350:])
        raise RuntimeError('Diagnostic did not finish')
    rows=list(csv.DictReader((out/'received.csv').open()))
    assert len(rows)==len((out/'poses.txt').read_text().splitlines())
    assert all(int(row['step'])==i and row['error']=='0' and row['refused']=='0' for i,row in enumerate(rows))
    assert all(int(row['liveAtExit'])==int(row['refusals'])==0 for row in csv.DictReader((out/'gpu-memory.csv').open()))
    print('Frames',len(rows),'Last',rows[-1],flush=True)

if __name__=='__main__':
    run(*sys.argv[1:])
