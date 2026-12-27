"""The Day contact pass follows static_lighting_visibility/close_solve.py.
Change only the disposable Cycles camera's near clip. Record both settings.
"""
import sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
import solve

class CloseCamera(solve.HemisphereTransport):
    def __init__(self,*args):
        super().__init__(*args)
        self.before=float(self.camera.clip_start)
        assert abs(self.before-.0001)<1.e-10
        self.camera.clip_start=1.e-6
        self.actual=float(self.camera.clip_start)
        assert 0.<self.actual<=1.0001e-6
        cameras.append(self)

if __name__=='__main__':
    folder,plan,*args=sys.argv[sys.argv.index('--')+1:]
    out=Path(folder)
    spec=solve.W/plan/'plan.json'
    cfg=solve.read(spec)
    assert cfg['contact'] and cfg['driver']==solve.sha(Path(__file__))
    assert cfg['solver']==solve.sha(Path(solve.__file__))
    cameras=[]
    solve.HemisphereTransport=CloseCamera
    solve.trace(out,plan,*args)
    assert len(cameras)==1
    q=cameras[0]
    assert q.actual==float(q.camera.clip_start)
    solve.write(out/'near.json',dict(before=q.before,effective=q.actual,script=solve.sha(Path(__file__)),
                plan=solve.sha(spec),start=solve.sha(out/'start.json'),end=solve.sha(out/'done.json')))
