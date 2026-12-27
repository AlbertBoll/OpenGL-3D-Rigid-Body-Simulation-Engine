"""One CPU batch through the Day hemisphere solver, on the selected G1 lights only."""
from pathlib import Path
import numpy as np
import sys
HERE=Path(__file__).resolve().parent
sys.path[:0]=[str(HERE.parent/'directional_lightmap'),str(HERE.parent/'irradiance_bake')]
from angular import HemisphereTransport,project
from transport import basis

def measure(sc,doc,out,write):
    assert len(doc['sites'])==64
    lamps=[o for o in sc.objects if o.type=='LIGHT' and not o.hide_render and o.data.energy]
    assert len(lamps)==30 and sum(o.data.type=='POINT' for o in lamps)==29
    for o in lamps:o.visible_camera=False
    assert all(o.data.use_shadow for o in lamps if o.data.type=='POINT')
    xy=np.array([x['point'] for x in doc['sites']]+[[0.,100.,0.]])
    n=np.array([x['normal'] for x in doc['sites']]+[[0.,1.,0.]])
    keys='max_bounces diffuse_bounces glossy_bounces transmission_bounces transparent_max_bounces seed'.split()
    settings={k:getattr(sc.cycles,k) for k in keys}
    q=HemisphereTransport(sc,out)
    for k,x in settings.items():setattr(sc.cycles,k,x)
    assert sc.cycles.device=='CPU' and not sc.render.use_simplify and not sc.cycles.use_denoising
    assert not sc.cycles.use_adaptive_sampling
    sc.render.image_settings.exr_codec='NONE'
    rays,signal,omega=q.trace(xy,n,2048,np.random.default_rng(31397))
    check=np.abs(signal[-1]-doc['skyValue']).max()
    assert check<.0002 and np.isfinite(signal).all(),check
    sh=project(n,rays,signal,omega)
    mean=np.einsum('bi,bij->bj',basis(n),sh)
    direct=np.einsum('bs,bsi->bi',np.einsum('bi,bsi->bs',n,rays)*omega,signal)/np.pi
    residual=np.abs(mean-direct).max()
    assert residual<1.e-5 and np.isfinite(sh).all() and np.abs(sh).max()<=65504
    paired=[float(np.linalg.norm(mean[j]-mean[j-1])) for j,row in enumerate(doc['sites']) if row['side']==-1]
    assert len(paired)==8
    write(out/'observation.json',dict(hemispheres=64,skyControl=1,perSite=2048,rig=doc['geometryKey'],
            settings=settings,skyError=float(check),anchorError=float(residual),maxAbs=float(np.abs(sh).max()),
            pairs=paired,E_over_pi=mean[:-1].tolist()))
    print('Gameplay hemisphere batch',signal.shape,'sky',check,'anchor',residual,'pairs',paired,flush=True)

def rooms(sc,doc,out,write):
    from transport import CyclesTransport
    assert len(doc['sites'])==142
    lamps=[o for o in sc.objects if o.type=='LIGHT' and not o.hide_render and o.data.energy]
    assert len(lamps)==30 and sum(o.data.type=='POINT' for o in lamps)==29
    for o in lamps:o.visible_camera=False
    keys='max_bounces diffuse_bounces glossy_bounces transmission_bounces transparent_max_bounces seed'.split()
    settings={k:getattr(sc.cycles,k) for k in keys}
    q=CyclesTransport(sc,out)
    for k,x in settings.items():setattr(sc.cycles,k,x)
    assert sc.cycles.device=='CPU' and not sc.render.use_simplify
    sc.render.image_settings.exr_codec='NONE'
    coeff=q.coefficients(np.array(doc['sites']),64,32,8)
    assert np.isfinite(coeff).all() and coeff.shape==(142,9,3)
    (out/'radiance.exr').rename(out/'rooms.exr')
    np.save(out/'sh.npy',coeff)
    local=q.atlas([doc['capture']],1024,512,24).reshape(512,1024,3)
    assert np.isfinite(local).all()
    np.save(out/'panorama.npy',local)
    write(out/'rooms.json',dict(points=142,perProbe=[64,32,8],panorama=[1024,512,24],
          total=q.probe_paths,settings=settings,peak=float(local.max()),mean=local.mean((0,1)).tolist(),
          coeffMax=float(abs(coeff).max()),key=doc['geometryKey']))
