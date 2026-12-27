"""Isolated diagnostic readback. No editing, mouse, focus manipulation or project saves.
The old observer exports 16384 rows. Change only its sampling mask and spare channels.
"""
from pathlib import Path
import os,sys,hashlib,shutil,time,subprocess,ctypes as c,json
from ctypes import wintypes as w
cwd=Path.cwd()
assert cwd.as_posix()=='C:/dev/GEngine-pre-editor' and __debug__
dest=cwd/'logs/pre_editor/lighting-transport'
original=cwd/'logs/pre_editor/light-delivery'
source=Path('C:/dev/GEngine-LocalProjects/SunTempleDelivery')
obs=original/'observe4/Release'
work=dest/'private'
project=work/'SunTempleDelivery'
profile=work/'user'
frag=Path('assets/Shaders/pbr_cascade_shadow.frag')
app=Path('GEngineEditor/GEngineEditor.exe')
binary='99352e7e210b1500fd4e1fcb3986208d6c931cbb5684ed4d20d24fe718fa8c91'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def read(p):return json.loads(p.read_bytes())
def write(p,o):
    with p.open('x') as f:json.dump(o,f,indent=1)
def check(folder,manifest):
    for r,h in manifest.items():
        p=folder/r
        assert p.resolve()==p and sha(p)==h,r
def room():
    b=shutil.disk_usage(cwd).free
    assert b>25*2**30
    return b
def setup():
    room()
    originals=read(original/'inventory.json')
    assert sha(obs.parent/'identity.json')==originals['evidence']['observe4/identity.json']
    assert sha(obs/app)==binary and sha(obs/frag)==read(obs.parent/'identity.json')['shaders'][frag.name]
    records={}
    check(source,originals['project'])
    work.mkdir()
    for tree,private in [(source,project),(obs,work/'Release')]:
        for p in tree.rglob('*'):
            assert p.resolve()==p
            if not p.is_file():continue
            q=private/p.relative_to(tree)
            assert q.resolve()==q and not q.exists()
            q.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(p,q)
            h=sha(p)
            assert sha(q)==h
            records[q.relative_to(work).as_posix()]=[p.as_posix(),h,q.stat().st_size]
    write(dest/'copies.json',records)
    shader=work/'Release'/frag
    s=shader.read_text(encoding='utf8')
    def replace(a,b):
        nonlocal s
        assert s.count(a)==1,a
        s=s.replace(a,b)
    replace('uniform int geSignalEnable;', '''uniform int geSignalEnable;
float ownedY=0.,unownedY=0.,peakY=0.,peakID=-1.;''')
    replace('    ddiff+=dpart*radiance*((80./d)*weight*visibility);','''    ddiff+=dpart*radiance*((80./d)*weight*visibility);
    float yLocal=dot(term*radiance*((80./d)*weight*visibility),vec3(.2126,.7152,.0722));
    if(castsShadow)ownedY+=yLocal;
    else unownedY+=yLocal;
    if(yLocal>peakY){peakY=yLocal;peakID=float(ordinal);}''')
    replace('if(geSignalEnable!=0 && (int(gl_FragCoord.x)%32)==16 && (int(gl_FragCoord.y)%32)==16){','''int qx=int(gl_FragCoord.x), qy=1079-int(gl_FragCoord.y);
    bool measure=(qx%32==16 && qy%32==7)
        || (qx>=990 && qx<1220 && qy>=120 && qy<420 && (qy==258 || qy==335 || (qx%8==0 && qy%8==0)))
        || (qx>=80 && qx<121 && qy>=502 && qy<540)
        || (qx>=820 && qx<1360 && qy>=772 && qy<1072 && (qy==855 || qy==972 || (qx%12==0 && qy%12==0)))
        || (qx>=480 && qx<710 && qy>=700 && qy<1020 && (qy==892 || (qx%8==0 && qy%8==0)));
    if(geSignalEnable!=0 && measure){''')
    replace('vec4(indirect,geSplits[14].w)','vec4(indirect,peakID)')
    replace('vec4(ddiff,1.)','vec4(ddiff,ownedY)')
    replace('vec4(subtotal-indirect-ddiff,1.)','vec4(subtotal-indirect-ddiff,unownedY)')
    replace('vec4(color,1.);','vec4(color,peakY);')
    shader.write_text(s,encoding='utf8')
    shutil.copyfile(shader,dest/'observed.frag')
    home=profile/'AppData/Local/GEngine/Editor'
    for folder in (home,profile/'AppData/Roaming',profile/'Temp'):folder.mkdir(parents=True)
    for name in ('scene-views.txt','imgui.ini','display.txt','ui-scale.txt'):
        shutil.copyfile(original/'fixedHall'/('start-'+name),home/name)
    print(len(records),'copies, observer',sha(shader),'free',room())
def close(pid):
    user=c.windll.user32
    cb=c.WINFUNCTYPE(w.BOOL,w.HWND,w.LPARAM)
    @cb
    def visitor(hwnd,_):
        p=w.DWORD()
        user.GetWindowThreadProcessId(w.HWND(hwnd),c.byref(p))
        if p.value==pid and user.IsWindowVisible(w.HWND(hwnd)):
            buf=c.create_unicode_buffer(512)
            user.GetWindowTextW(w.HWND(hwnd),buf,512)
            if 'GEngine' in buf.value or 'Sun Temple' in buf.value:
                print('closing',pid,buf.value,flush=True)
                user.PostMessageW(w.HWND(hwnd),16,0,0)
        return True
    user.EnumWindows(visitor,0)
def run(name,label):
    assert name in ['Source','Grazing','Passage'] and label.isalnum()
    room()
    assert sha(work/'Release'/app)==binary and sha(work/'Release'/frag)==sha(dest/'observed.frag')
    originals=read(original/'inventory.json')['project']
    check(project,originals)
    out=dest/label
    out.mkdir()
    prefs=profile/'AppData/Local/GEngine/Editor'
    for f in ('scene-views.txt','imgui.ini','display.txt','ui-scale.txt'):
        shutil.copyfile(original/'fixedHall'/('start-'+f),prefs/f)
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('GENGINE','GE43_','JPH_'))}
    env.update(USERPROFILE=str(profile),LOCALAPPDATA=str(profile/'AppData/Local'),APPDATA=str(profile/'AppData/Roaming'),
               TEMP=str(profile/'Temp'),TMP=str(profile/'Temp'),GENGINE_REVIEW_LOADING_TRACE=str(out/'opening.csv'),
               GENGINE_REVIEW_DERIVED_TRACE=str(out/'derived.csv'))
    command=[str(work/'Release'/app),'--project',str(project/('Baked'+name+'.geproject'))]
    start=time.time()
    with (out/'console.log').open('xb') as f:
        startup=subprocess.STARTUPINFO()
        startup.dwFlags|=subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow=4 # SW_SHOWNOACTIVATE
        process=subprocess.Popen(command,env=env,cwd=out,stdout=f,stderr=f,startupinfo=startup,creationflags=subprocess.CREATE_NO_WINDOW)
        print(name,process.pid,flush=True)
        rec=dict(start=start,cmd=command,pid=process.pid,exe=binary,shader=sha(dest/'observed.frag'),space=room())
        write(out/'start.json',rec)
        try:
            while process.poll() is None and time.time()-start<160:
                time.sleep(.5)
                room()
                if (out/'opening.csv').exists():
                    txt=(out/'opening.csv').read_text(errors='ignore')
                    if 'mark,refused-or-cancelled' in txt:raise ValueError('admission refused')
                    if 'mark,input-enabled' in txt:break
            else:raise RuntimeError('open')
            assert ',1920,1080,1920,1080,4,' in txt
            time.sleep(2)
            request=out/'delivery.request'
            request.touch(exist_ok=False)
            for _ in range(100):
                if not request.exists():break
                time.sleep(.1)
            time.sleep(.4)
            assert (out/'resolved.fp16').stat().st_size==1920*1080*8
            n=int.from_bytes((out/'signals.raw').read_bytes()[:4],'little')
            print('row count',n,flush=True)
            assert 0<n<=16384
        finally:
            if process.poll() is None:close(process.pid)
            result=process.wait(timeout=35)
            if (prefs/'GEngine.log').exists():shutil.copyfile(prefs/'GEngine.log',out/'GEngine.log')
            write(out/'finish.json',dict(end=time.time(),exit=result,space=room()))
            print('exit',result,flush=True)
        assert result==0
        check(project,originals)
        log=(out/'GEngine.log').read_text(errors='replace')
        assert 'Directional lightmap bound 1040 static draws' in log and 'allocation refusals 0' in log and 'fallback=1' not in log
if __name__=='__main__':
    if sys.argv[1]=='setup':setup()
    else:
        for name in sys.argv[1:]:run(name.split('_')[0],name.replace('_',''))
