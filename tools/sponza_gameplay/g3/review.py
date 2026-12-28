"""Drive only the stock guarded Showcase process, reusing G2's tested actions."""
from pathlib import Path
import sys
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'g2'))
import flight,ordinary as o
G2=o.W
W=G2.parent/'gameplay-g3'
assert W.resolve()==W and __debug__
o.W=flight.W=o.g.WORK=o.drive.WORK=o.timing.WORK=o.observe.WORK=W
assert o.g.HERE==HERE.parent and o.PROJECT.parent==o.SHOW

def replay(label,*names):
    out=W/label
    for step in names:
        if step in ('game-loaded','sun-loaded','cafe-loaded','cafe-night-loaded','sandbox-loaded'):
            import time
            expected={'game-loaded':'Sponza Night Gameplay','sun-loaded':'Sponza Day Cinematic',
                'cafe-loaded':'Bistro Day','cafe-night-loaded':'Bistro Night','sandbox-loaded':'Untitled Sandbox'}[step]
            if expected!='Untitled Sandbox':expected='project://Assets/Scenes/Showcase/'+expected+'.gescene'
            start=time.monotonic()
            while time.monotonic()-start<165:
                o.process(out)
                log=o.logtext(out)
                if 'Opening stopped' in log or '[critical]' in log:raise RuntimeError(log[-512:])
                if log.rsplit('Scene presented ',1)[-1].startswith(expected):
                    time.sleep(.75)
                    break
                time.sleep(.3)
            else:raise RuntimeError('Waiting for '+expected)
        elif step=='forward':
            flight.fly(label,'forward',1)
        elif step=='glint' or step=='status':
            o.route(label,step)
        elif step in ('bnight','bday'):
            o.process(out)
            last=o.logtext(out).rsplit('Scene presented ',1)[-1]
            assert last.startswith('Untitled Sandbox')
            debit=6339 if step=='bnight' else 5167
            free=o.capacity(out)
            ok=free-debit>1260+64
            decision=dict(sandbox=free,observed=debit,forecastFree=free-debit,requiresMoreThan=1260+64,
                 admitted=ok,guard=o.sha(HERE.parent/'g2/ordinary.py'),
                 prior=o.sha(W.parent/'unified-showcase/normal-editor/switch1/board.csv'))
            o.put(out/(step+'-entry.json'),decision)
            print(step,decision,flush=True)
            if not ok:return
            o.route(label,step)
        elif step in ['scene-select','open','edit',*o.VIEWS.values(),'point27','empty','day-select','day','compat','close']:
            o.route(label,step)
        elif step in ('free-start','arc','docked','recall','votive','backday','bistroday','backbistro'):
            f=G2/('editor03' if step in ('recall','votive') else 'editor04')/(step+'.json')
            args=o.read(f)['argv']
            o.drive.drive(label,step,*args)
        elif step=='nightmove':
            assert o.logtext(out).rsplit('Scene presented ',1)[-1].startswith('project://Assets/Scenes/Showcase/Bistro Night.gescene')
            o.drive.drive(label,step,'tap','1919','231','wait','.9','hover','1211','694',
                'shot','modules','idle','motion','1211','694','wait','.7')
            o.drive.drive(label,'nightend','hover','627','60','shot','tap','2334','127','wait','.6')
        else:raise ValueError(step)
        print('G3',step,flush=True)

if __name__=='__main__':
    mode,label,*steps=sys.argv[1:]
    assert label.startswith('editor') and label.isalnum()
    if mode=='start':o.stage(label,*steps)
    elif mode=='route':replay(label,*steps)
    elif mode=='action':o.drive.drive(label,*steps)
    elif mode=='time':o.timing.summarize(W/label)
    elif mode=='entry':print(W,o.PROFILE,o.PREFS,[(k,(o.PROFILE/k).stat().st_nlink) for k in o.PREFS])
    else:raise ValueError(mode)
