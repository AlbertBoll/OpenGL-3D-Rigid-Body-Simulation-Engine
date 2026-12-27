"""Dispatch only microextra using the same near-contact camera as the CPU microplan job."""
from pathlib import Path
import sys
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from night import *
import night
folder,start,stop,seed=sys.argv[sys.argv.index('--')+1:]
out=Path(folder)
assert out.parent==W and out.resolve()==out
admitted=read(W/'dgeo/admitted.json')
assert admitted['driver']==sha(Path(night.__file__)) and admitted['blend']==sha(solve.REF)
assert admitted['geometry']==sha(W/'dgeo/meta.json')
assert admitted['rig']==sha(F) and admitted['solver']==sha(Path(solve.__file__))
cfg=read(W/'microextra/plan.json')
assert cfg['supplement']==admitted['source'] and cfg['cpu'] and int(seed)==cfg['sensorSeed']
solve.setup=setup
micro_camera()
solve.trace(out,'microextra','cpu','256',start,stop,seed)
assert len(near.cameras)==1 and near.cameras[0].actual==near.cameras[0].camera.clip_start
write(out/'complete.json',dict(driver=sha(Path(night.__file__)),wrapper=sha(Path(__file__)),lighting=sha(out/'lighting.json'),
       info=sha(out/'start.json'),blocks=sha(out/'timing.csv'),end=sha(out/'done.json')))
