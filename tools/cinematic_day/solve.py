"""Trace incident hemispheres inside the exact frozen Day scene, in recoverable blocks.

The camera sees sky and real surfaces. The finite sun contributes on subsequent
segments only. Direct lighting on the first surface belongs to GEngine.
"""
import sys,time,math,os
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[2]
V=ROOT/'docs/pre_editor/static_lighting_visibility'
sys.path[:0]=[str(V),str(ROOT/'tools/directional_lightmap'),str(ROOT/'tools/irradiance_bake')]
from common import sha,read,write,Y,unit
from angular import HemisphereTransport,project
import bpy,numpy as np
from mathutils import Vector

L=ROOT/'logs/pre_editor'
W=L/'cinematic-day'
REF=L/'sponza-cinematic/jobs/scene-day-final/Sponza Day Cinematic.blend'
RAYS=2048
BLOCK=8192
def setup(out,device):
    source=read(W/'dgeo/admitted.json')
    assert source['blend']==sha(REF) and bpy.app.build_hash.decode()=='2f5ec98689b8'
    bpy.ops.wm.open_mainfile(filepath=str(REF),load_ui=False,use_scripts=False)
    sc=bpy.context.scene
    lamps=[o for o in sc.objects if o.type=='LIGHT' and not o.hide_render and o.data.energy]
    assert len(lamps)==1
    lamp=lamps[0]
    axis=lamp.matrix_world.to_quaternion()@Vector((0,0,1))
    assert lamp.data.type=='SUN' and math.isclose(lamp.data.energy,26.4,rel_tol=.000001)
    assert np.allclose(lamp.data.color,[1,.758,.488]) and abs(math.degrees(lamp.data.angle)-.54)<.000001
    assert np.allclose(axis,Vector((.684,1,.153)).normalized(),atol=1.e-6)
    lamp.visible_camera=False
    bg=sc.world.node_tree.nodes['Background']
    assert np.allclose(bg.inputs['Color'].default_value,[.417,.632,1,1]) and bg.inputs['Strength'].default_value==7
    c=sc.cycles
    keys='max_bounces diffuse_bounces glossy_bounces transmission_bounces transparent_max_bounces seed'.split()
    settings=[getattr(c,k) for k in keys]
    assert settings==[10,6,5,8,48,31397] and not sc.render.use_simplify
    assert not any(i.source=='FILE' and i.users and not i.packed_file and not Path(bpy.path.abspath(i.filepath)).is_file() for i in bpy.data.images)
    q=HemisphereTransport(sc,out)
    for k,v in zip(keys,settings):setattr(c,k,v)
    if device=='optix':
        pref=bpy.context.preferences.addons['cycles'].preferences
        pref.compute_device_type='OPTIX'
        pref.refresh_devices()
        for d in pref.devices:
            d.use=d.type=='OPTIX' and '3070' in d.name
            print('Device',d.name,d.type,d.use,flush=True)
        assert sum(d.use for d in pref.devices)==1
        c.device='GPU'
    else:assert device=='cpu'
    assert not c.use_denoising and c.use_light_tree and not c.use_adaptive_sampling
    sc.render.image_settings.exr_codec='NONE'
    sc.render.use_file_extension=True
    return q,dict(zip(keys,settings))

def trial():
    support=np.memmap(W/'psupport/sites.bin','<f4','r').reshape(-1,9)
    xyz=support[np.linspace(0,len(support)-1,BLOCK).astype(int),2:8].copy()
    xyz[:16]=[0,100,0,0,1,0]
    return xyz

def trace(out,plan,device,batch='128',start='0',end='0',seed='31397'):
    t=time.monotonic()
    batch,start,end,seed=map(int,(batch,start,end,seed))
    sites=W/plan/'sites.npy'
    if plan=='trial':
        xyz=trial()
        sites=out/'sites.npy'
        np.save(sites,xyz)
    else:
        xyz=np.load(sites,mmap_mode='r')
        assert sha(sites)==read(W/plan/'plan.json')['sites']
    stop=min(end or len(xyz),len(xyz))
    assert xyz.shape[1]==6 and 0<=start<stop and start%BLOCK==0 and BLOCK%batch==0
    q,settings=setup(out,device)
    pins=[Path(__file__),ROOT/'tools/directional_lightmap/angular.py',ROOT/'tools/irradiance_bake/transport.py']
    info=dict(geometry=sha(W/'dgeo/meta.json'),inputs=sha(W/'dgeo/admitted.json'),plan=plan,sites=sha(sites),
          first=start,until=stop,total=len(xyz),batch=batch,block=BLOCK,rays=RAYS,device=device,seed=seed,
          settings=settings,scene=sha(REF),driver={p.name:sha(p) for p in pins})
    write(out/'start.json',info)
    print('START',info,flush=True)
    rng=np.random.default_rng(seed)
    if start:rng.random((start,2))
    with (out/'timing.csv').open('x') as f:
        f.write('first,count,seconds,meanQ,maxQ,p95noise,p99peak,sha256\n')
        for i in range(start,stop,BLOCK):
            tick=time.monotonic()
            if (W/'halt').exists():raise RuntimeError('Operator halt at block boundary')
            p=xyz[i:min(stop,i+BLOCK)].astype(float)
            n=unit(p[:,3:])
            assert np.isfinite(p).all() and np.allclose(np.linalg.norm(n,axis=1),1)
            data=np.empty((len(p),30),'<f4')
            steps=q.batches(p[:,:3],n,RAYS,rng,batch)
            for j,(rays,light,omega) in zip(range(0,len(p),batch),steps,strict=True):
                sl=slice(j,j+batch)
                if plan=='trial' and not i and not j:
                    sky=7*np.array([.417,.632,1])
                    delta=np.max(abs(light[:16]-sky))
                    print('OPEN SKY',delta,light[:16].mean((0,1)),light.max(),flush=True)
                    assert delta<.0002 and np.ptp(light[16:])>.05
                values=project(n[sl],rays,light,omega)
                data[sl,:27]=values.reshape(-1,27)
                terms=(light@Y)*omega*np.maximum(0.,np.einsum('bi,bji->bj',n[sl],rays))/np.pi
                a=terms.sum(1)
                data[sl,27]=a
                data[sl,28]=np.sqrt(np.maximum(0.,(terms**2).sum(1)-a*a/RAYS))
                data[sl,29]=terms.max(1)
            assert np.isfinite(data).all() and abs(data).max()<=65504 and np.min(data[:,:3])>=0
            dest=out/(str(i)+'.f32')
            with dest.open('xb') as fp:fp.write(data.tobytes())
            dur=time.monotonic()-tick
            f.write(','.join(map(str,[i,len(p),dur,data[:,27].mean(),data[:,27].max(),
                       np.percentile(data[:,28],95),np.percentile(data[:,29],99),sha(dest)]))+'\n')
            f.flush()
            print('SOLVED',i+len(p),stop,dur,time.monotonic()-t,flush=True)
    assert q.probe_paths==(stop-start)*RAYS
    write(out/'done.json',dict(paths=q.probe_paths,elapsed=time.monotonic()-t))
if __name__=='__main__':
    out,*args=sys.argv[sys.argv.index('--')+1:]
    trace(Path(out),*args)
