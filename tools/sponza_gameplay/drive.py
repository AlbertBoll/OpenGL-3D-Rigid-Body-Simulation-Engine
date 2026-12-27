"""Foreground-only actions on the exact Editor PID launched by observe.py."""
from observe import *
from ctypes import wintypes as wt
from PIL import ImageGrab
user.WindowFromPoint.argtypes=[wt.POINT]
user.WindowFromPoint.restype=wt.HWND
user.GetClientRect.argtypes=[wt.HWND,ctypes.POINTER(wt.RECT)]
user.IsWindowEnabled.argtypes=[wt.HWND]
user.IsZoomed.argtypes=[wt.HWND]
user.ShowWindow.argtypes=[wt.HWND,ctypes.c_int]

def drive(label,name,*args):
    out=WORK/label
    check(out.resolve()==out and out.parent==WORK and name.replace('-','').isalnum(),'Session path')
    check(not (out/'cost.json').exists() and not (out/(name+'.json')).exists(),'Completed or duplicate operation')
    job=read(out/'start.json')
    proc=psutil.Process(job['pid'])
    check(proc.create_time()==job['created'] and Path(proc.exe())==EDITOR and proc.cwd()==job['cwd']
          and proc.cmdline()==read(out/'plan.json')['args'],'Different process')
    hwnd=window_for(job['pid'])
    check(hwnd and user.IsWindowEnabled(hwnd),'No active Editor')
    def focus():
        check(proc.is_running() and user.GetForegroundWindow()==hwnd,'Editor must be foreground')
    def point(x,y):
        focus()
        rect=wt.RECT()
        user.GetClientRect(hwnd,ctypes.byref(rect))
        check(0<=x<rect.right and 0<=y<rect.bottom,('Outside',x,y))
        p=wt.POINT(x,y)
        user.ClientToScreen(hwnd,ctypes.byref(p))
        check(user.WindowFromPoint(p)==hwnd,'Obscured client')
        return p
    def hover(x,y):
        p=point(x,y)
        user.SetCursorPos(p.x,p.y)
        time.sleep(.12)
        focus()
    def tap(x,y,count):
        hover(x,y)
        for _ in range(count):
            point(x,y)
            user.mouse_event(2,0,0,0,0)
            time.sleep(.058)
            user.mouse_event(4,0,0,0,0)
            time.sleep(.071)
        time.sleep(.22)
    def take(dest):
        focus()
        check(not dest.exists(),'Capture exists')
        a=point(0,0)
        rect=wt.RECT()
        user.GetClientRect(hwnd,ctypes.byref(rect))
        b=point(rect.right-1,rect.bottom-1)
        # Verify the window is unobscured at the centre as well.
        point(rect.right//2,rect.bottom//2)
        image=ImageGrab.grab(bbox=(a.x,a.y,b.x+1,b.y+1),all_screens=True)
        focus()
        with dest.open('xb') as f:image.save(f,format='PNG',compress_level=3)
        print(dest.name,image.size)
    events=[]
    steps=iter(args)
    for op in steps:
        then=qpc()
        if op=='focus':
            user.SetForegroundWindow(hwnd)
            time.sleep(.3)
            focus()
        elif op=='max':
            focus()
            if not user.IsZoomed(hwnd):user.ShowWindow(hwnd,3)
            time.sleep(1.)
        elif op=='wheel':
            x,y,n=int(next(steps)),int(next(steps)),int(next(steps))
            check(abs(n)<=12,'Scroll')
            hover(x,y)
            for _ in range(abs(n)):
                focus()
                user.mouse_event(0x800,0,0,120 if n>0 else -120,0)
                time.sleep(.085)
            time.sleep(.3)
        elif op=='split':
            x,y,dy=int(next(steps)),int(next(steps)),int(next(steps))
            check(abs(dy)<650,'Splitter travel')
            hover(x,y)
            user.mouse_event(2,0,0,0,0)
            try:
                time.sleep(.1)
                for i in range(1,13):
                    p=point(x,y+round(i*dy/12))
                    user.SetCursorPos(p.x,p.y)
                    time.sleep(.049)
            finally:user.mouse_event(4,0,0,0,0)
            time.sleep(.4)
        elif op in ('tap','double','hover','motion'):
            x,y=int(next(steps)),int(next(steps))
            if op=='hover':hover(x,y)
            elif op!='motion':tap(x,y,2 if op=='double' else 1)
            else:
                # A small continuous look around the piloted pose. Escape
                # after the observation cancels rather than saving the move.
                hover(x,y)
                user.mouse_event(8,0,0,0,0)
                try:
                    time.sleep(.25)
                    a=qpc()
                    start=time.perf_counter()
                    for k in range(144):
                        focus()
                        user.mouse_event(1,2 if k<72 else -2,0,0,0)
                        time.sleep(max(0.,start+(k+1)/36-time.perf_counter()))
                    b=qpc()
                    time.sleep(.16)
                    events.append(dict(window='moving',start=a,end=b,events=144))
                finally:
                    user.mouse_event(16,0,0,0,0)
                time.sleep(.2)
        elif op=='idle':
            focus()
            time.sleep(1.5)
            a=qpc()
            time.sleep(4.)
            focus()
            events.append(dict(window='stationary',start=a,end=qpc()))
        elif op=='esc':
            focus()
            user.keybd_event(27,user.MapVirtualKeyW(27,0),0,0)
            time.sleep(.08)
            user.keybd_event(27,user.MapVirtualKeyW(27,0),2,0)
            time.sleep(.26)
        elif op=='new':
            focus()
            user.keybd_event(17,user.MapVirtualKeyW(17,0),0,0)
            try:
                user.keybd_event(78,user.MapVirtualKeyW(78,0),0,0)
                time.sleep(.085)
                user.keybd_event(78,user.MapVirtualKeyW(78,0),2,0)
            finally:user.keybd_event(17,user.MapVirtualKeyW(17,0),2,0)
            time.sleep(.6)
        elif op=='search':
            term=next(steps)
            check(term in ('gameplay','cinematic','bistro','27','clear'),'Search term')
            tap(int(next(steps)),int(next(steps)),1)
            def key(k,down):
                user.keybd_event(k,user.MapVirtualKeyW(k,0),0 if down else 2,0)
                time.sleep(.036)
            key(17,True)
            try:key(65,True);key(65,False)
            finally:key(17,False)
            for k in ([8] if term=='clear' else list(map(ord,term.upper()))):
                focus()
                key(k,True)
                key(k,False)
            time.sleep(.4)
        elif op=='wait':
            duration=float(next(steps))
            check(0<=duration<=20,'Delay')
            time.sleep(duration)
        elif op=='shot':
            take(out/(name+'.png'))
        elif op=='modules':
            modules=[x.path for x in proc.memory_maps() if x.path.lower().endswith(('.exe','.dll'))]
            put(out/(name+'-modules.json'),modules)
        elif op=='finish':
            check(len(args)==1,'Close separately')
            put(out/'finish',b'WM_CLOSE')
        else:raise RuntimeError(op)
        events.append(dict(action=op,start=then,end=qpc()))
    put(out/(name+'.json'),dict(argv=args,pid=proc.pid,events=events))

if __name__=='__main__':drive(*sys.argv[1:])
