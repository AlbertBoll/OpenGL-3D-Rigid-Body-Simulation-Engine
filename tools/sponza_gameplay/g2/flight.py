"""Focused Free View measurement. Endpoint screenshots and a stationary window bracket real view input."""
from ordinary import *

def fly(label,key,sign):
    assert label.startswith('editor') and label.isalnum() and key.isalpha()
    d=W/label
    assert not (d/(key+'.json')).exists()
    assert 'Active scene project://Assets/Scenes/Showcase/Sponza Night Gameplay.gescene' in logtext(d)
    app,win=process(d)
    def focus():
        assert app.is_running() and user.GetForegroundWindow()==win and user.IsWindowEnabled(win)
    def advance(on):
        user.keybd_event(87,user.MapVirtualKeyW(87,0),0 if on else 2,0)
    assert sign in [-1,1]
    drive.drive(label,key+'-focus','hover','1177','743','wait','.28')
    events=[]
    focus()
    held=False
    user.mouse_event(8,0,0,0,0)
    try:
        # Ordinary Free View waits for an actual drag before allowing fly navigation.
        time.sleep(.2)
        for k in range(4):
            focus()
            user.mouse_event(1,6*sign,0,0,0)
            time.sleep(.06)
        time.sleep(.35)
        focus()
        start=qpc()
        wall=time.perf_counter()
        for k in range(180):
            focus()
            if k in (10,64,128):
                held=True
                advance(True)
                events.append(dict(action='W down',at=qpc()))
            if k in (22,76,140):
                advance(False)
                held=False
                events.append(dict(action='W up',at=qpc()))
            user.mouse_event(1,sign*(3 if k<75 or k>=159 else -3),0,0,0)
            time.sleep(max(0,wall+(k+1)/36-time.perf_counter()))
        end=qpc()
        time.sleep(.15)
    finally:
        if held:advance(False)
        user.mouse_event(16,0,0,0,0)
    focus()
    events.append(dict(window='moving',start=start,end=end,events=180))
    put(d/(key+'.json'),dict(pid=app.pid,events=events,sign=sign,driver=sha(HERE/'flight.py'),
                  method='Maximized Free View, initial drag, continuous look and three forward pulses'))
    drive.drive(label,key+'-end','hover','627','60','wait','.85','shot')
    def frame(tag):
        with Image.open(d/(tag+'.png')) as im:return np.array(im.convert('RGB'),dtype='i2')[230:1240,400:2150]
    print(key,'screen MAE vs start',float(abs(frame(key+'-end')-frame('free-start')).mean()),flush=True)
if __name__=='__main__':fly(sys.argv[1],sys.argv[2],int(sys.argv[3]))
