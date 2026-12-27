"""Check the archived pilot at both near clips with the same CPU scene and seed."""
import sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
if '--' in sys.argv:
    from night import *
    out=Path(sys.argv[-1])
    q,settings=setup(out,'cpu')
    doc=read(PROBE)
    xyz=np.array([r['point'] for r in doc['sites']]+[[0.,100.,0.]])
    n=np.array([r['normal'] for r in doc['sites']]+[[0.,1.,0.]])
    previous=np.array(read(G1/'transport/observation.json')['E_over_pi'])
    close=np.array(read(W/'cpucheck01/repeats.json')['repeats'][0]['incident'])[:-1]
    rows=[]
    for clip in (q.before,50.e-6,25.e-6,10.e-6,2.e-6,q.actual):
        q.camera.clip_start=clip
        rays,light,omega=q.trace(xyz,n,2048,np.random.default_rng(31397))
        sh=solve.project(n,rays,light,omega)
        mean=np.einsum('bi,bij->bj',basis(n),sh)[:-1]
        rows.append(dict(clip=float(q.camera.clip_start),stone=mean[50],toPrior=abs(mean-previous).max(),toClose=abs(mean-close).max()))
        print('CLIP',rows[-1],flush=True)
    write(out/'proximity.json',dict(rows=rows,control=sha(G1/'transport/observation.json'),new=sha(W/'cpucheck01/repeats.json')))
    assert rows[-1]['toClose']<.0002 and rows[0]['toPrior']<.0002
else:
    from batch import *
    key=sys.argv[1]
    check()
    cmd=blend(Path(__file__),W/key)
    job(key,cmd,[*drivers,Path(__file__),G1/'sites3/fixtures.json',G1/'transport/observation.json',W/'cpucheck01/repeats.json'],'trial',pending=64*M)
    print(read(W/key/'proximity.json')['rows'])
