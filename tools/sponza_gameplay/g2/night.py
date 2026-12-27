"""Gameplay-only adapter for the unchanged Day block solver. Blender background, offline only."""
import sys,math,hashlib,json
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
W=ROOT/'logs/pre_editor/gameplay-g2'
G1=W.parent/'gameplay-g1'
sys.path.insert(0,str(ROOT/'tools/cinematic_day'))
import near,solve
from solve import sha,read,write,unit,np,bpy,Vector
from transport import basis
solve.W=W
solve.REF=W.parent/'sponza-cinematic/jobs/scene-night-final/Sponza Night Cinematic.blend'
F=G1/'rig/fixtures.json'
PROBE=G1/'sites3/fixtures.json'
assert __debug__ and bpy.app.build_hash.decode()=='2f5ec98689b8'
assert solve.BLOCK==8192 and solve.RAYS==2048

def adapter(out):
    # The immutable G1 script dispatches a job at import. Execute its checked
    # definitions up to dispatch, with its original globals, in a private namespace.
    file=HERE.parent/'cycles.py'
    assert sha(file)==read(G1/'roomlight/job.json')['pins'][str(file)]=='a30e73fe51d20fd6628e7db53c37a1b0b78e7dc476fcaa99cf15a4b5fe75c29b'
    source=file.read_text(encoding='utf8')
    prefix,sep,tail=source.partition("\nif job=='law':check_law()")
    assert sep and tail.startswith("\nelif job=='pair':")
    before=sys.argv
    ns=dict(__file__=str(file),__name__='frozen_gameplay')
    try:
        sys.argv=[str(file),'--',str(out),'bounce',str(F)]
        exec(compile(prefix,str(file),'exec'),ns)
    finally:sys.argv=before
    doc=ns['doc']
    assert sha(F)==read(W/'dgeo/source.json')['rig'] and len(doc['configs']['C'])==29
    assert sha(solve.REF)==doc['source']==read(W/'dgeo/source.json')['blend']
    return ns

def device(sc):
    pref=bpy.context.preferences.addons['cycles'].preferences
    pref.compute_device_type='OPTIX'
    pref.refresh_devices()
    for d in pref.devices:d.use=d.type=='OPTIX' and '3070' in d.name
    chosen=[d for d in pref.devices if d.use]
    assert len(chosen)==1 and '3070 Laptop' in chosen[0].name
    sc.cycles.device='GPU'
    assert sc.cycles.device=='GPU'
    print('Only device',chosen[0].name,chosen[0].type,flush=True)
    return chosen[0].name

def micro_camera():
    # Only the isolated normal-coordinate contact subset uses this camera.
    # Subtract the built-in near offset along the same ray, leaving 1 nm.
    # The actual effective range is verified with an occluder on this backend.
    import angular
    original=angular.update_custom_camera_shader
    def compile_contact(camera,report):
        shader=camera.custom_shader
        code=shader.as_string()
        assert code.count('position = origin;')==1 and abs(float(camera.clip_start)-1.e-6)<1.e-12
        shader.clear()
        shader.write(code.replace('position = origin;','position = origin - ray * 0.000000999;'))
        return original(camera,report)
    angular.update_custom_camera_shader=compile_contact

def gap_test(out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc=bpy.context.scene
    sc.world=bpy.data.worlds.new('White open control')
    sc.world.use_nodes=True
    bg=sc.world.node_tree.nodes['Background']
    bg.inputs['Color'].default_value=(1,1,1,1)
    bg.inputs['Strength'].default_value=1.
    ground=-9.238719940185547e-7
    mesh=bpy.data.meshes.new('Exact horizontal support')
    # Use explicit world vertices as on the real packed paving. A transformed
    # card adds its own single-precision rotation and object-space translation.
    mesh.from_pydata([(-.5,ground,-.5),(-.5,ground,.5),(.5,ground,.5),(.5,ground,-.5)],[],[(0,1,2),(0,2,3)])
    obj=bpy.data.objects.new('Support',mesh)
    sc.collection.objects.link(obj)
    m=bpy.data.materials.new('Absorber')
    m.use_nodes=True
    tree=m.node_tree
    bsdf=tree.nodes.new('ShaderNodeBsdfDiffuse')
    bsdf.inputs['Color'].default_value=(0.,0.,0.,1.)
    tree.links.new(bsdf.outputs[0],tree.nodes['Material Output'].inputs[0])
    obj.data.materials.append(m)
    near.cameras=[]
    q=near.CloseCamera(sc,out)
    if 'cpu' in out.name:sc.cycles.device='CPU'
    else:device(sc)
    x=np.array([[0,ground+h,0] for h in (37.e-9,74.e-9,2.e-6,-.01)])
    normals=np.repeat([[0.,-1.,0.]],4,axis=0)
    def emit():
        _,v,_=q.trace(x,normals,2048,np.random.default_rng(31397))
        return np.count_nonzero(v[:,:,0]>.5,axis=1)
    before=emit()
    micro_camera()
    after=emit()
    print('Open rays at 37 nm, 74 nm, 2 um, no blocker',before,after,flush=True)
    write(out/'nanometres.json',dict(before=before,after=after,plane=ground,samples=2048))
    assert np.array_equal(after,[0,0,0,2048]) and before[0]>1500 and before[1]>1500

def units(out):
    ns=adapter(out)
    rig=ns['doc']['configs']['C']
    ns['doc']['configs']['C']=[rig[7],rig[26]]
    raw=ns['point']
    def gpu(sc,*args):
        if sc.cycles.device!='GPU':device(sc)
        return raw(sc,*args)
    ns['point']=gpu
    ns['check_law']()
    rows=read(out/'units.json')
    prior=read(G1/'units/units.json')
    assert len(rows)==len(prior)==10
    for a,b in zip(rows,prior):
        assert a['owner']==b['owner'] and a['d']==b['d'] and a['analytic']==b['analytic']
    # Probe shadow linking on the selected backend. This reproduces a
    # stationary emitter inside a shell with an independent solid in front.
    sc=bpy.context.scene
    shell=bpy.data.collections.new('Architecture')
    co=rig[7]['light']
    light=raw(sc,'owner',(0,0,1.2),co)
    light.data.use_shadow=True
    light.light_linking.blocker_collection=shell
    bpy.ops.mesh.primitive_plane_add(size=2,location=(0,0,.7))
    panel=bpy.context.object
    panel.visible_camera=False
    def measure(mode):
        sc.render.filepath=str(out/(mode+'.exr'))
        assert bpy.ops.render.render(write_still=True)=={'FINISHED'}
        a=np.asarray(bpy.data.images.load(sc.render.filepath).pixels[:]).reshape(-1,4)
        return a[:,:3].mean(0)
    receiver=next(o for o in sc.objects if o.type=='MESH' and o!=panel)
    shell.objects.link(receiver)
    excluded=measure('fixture')
    shell.objects.link(panel)
    blocked=measure('wall')
    aim=np.array(co['color'])*(co['intensity']*80/math.pi/1.2)*np.clip(
        (1.-1.2/co['range'])/(1.-co['attenuation']['fadeStartFraction']),0.,1.)**2
    assert np.allclose(excluded,aim,rtol=.003) and np.max(abs(blocked))<1.e-6,(excluded,aim,blocked)
    write(out/'law.json',dict(device='OPTIX',maximum=max(a['error'] for a in rows),prior=sha(G1/'units/units.json'),
          fixture=excluded,wall=blocked,analytic=aim,unit=sha(out/'units.json')))
    print('Shadow linking',excluded,blocked,flush=True)
    gap_test(out)

def setup(out,backend):
    assert backend in ('optix','cpu')
    ns=adapter(out)
    sc=ns['open_control']()
    ns['replace'](sc,'C')
    recipe=read(solve.REF.parent/'recipe.json')
    lamps=[o for o in sc.objects if o.type=='LIGHT' and not o.hide_render and o.data.energy]
    assert len(lamps)==30
    for lamp in lamps:lamp.visible_camera=False
    sun,=[l for l in lamps if l.data.type=='SUN']
    assert np.allclose(sun.data.color,recipe['beamColor']) and abs(sun.data.energy-recipe['beam'])<1.e-6
    assert abs(math.degrees(sun.data.angle)-recipe['diameter'])<1.e-6
    axis=sun.matrix_world.to_quaternion()@Vector((0,0,1))
    assert np.allclose(axis,Vector(recipe['toward']).normalized(),atol=1.e-6)
    background=sc.world.node_tree.nodes['Background']
    assert np.allclose(background.inputs['Color'].default_value,[*recipe['sky'],1]) and abs(background.inputs['Strength'].default_value-recipe['dome'])<1.e-6
    sky=np.array(recipe['sky'])*recipe['dome']
    models=[o for o in sc.objects if o.type=='MESH' and not o.hide_render]
    blocking=bpy.data.collections['Point blockers']
    added=bpy.data.collections['Gameplay | C']
    assert len(added.objects)==87 and len(models)==len(blocking.objects)+87
    geometry=read(W/'dgeo/meta.json')
    counts=[len(o.data.loop_triangles) for o in models]
    assert sum(counts)==geometry['total'],(len(models),sum(counts),geometry['total'])
    powers=[]
    for i,r in enumerate(ns['doc']['configs']['C']):
        n=str(i+1)
        lamp=sc.objects['Lantern '+n]
        cfg=r['light']
        assert lamp in lamps and lamp.data.type=='POINT' and lamp.data.use_shadow
        assert lamp.light_linking.blocker_collection==blocking and not lamp.visible_camera
        assert np.allclose(lamp.location,r['position']) and np.allclose(lamp.data.color,cfg['color'])
        assert np.isclose(lamp.data.energy,4*math.pi*80*cfg['intensity'])
        assert not lamp.data.shadow_soft_size
        assert lamp.data.node_tree.nodes['Emission'].inputs['Strength'].is_linked
        pane=sc.objects[n+' Milk glass']
        mat=pane.data.materials[0]
        assert mat.cycles.emission_sampling=='NONE' and mat.node_tree.nodes['Principled BSDF'].inputs['Emission Strength'].default_value==0
        assert all(sc.objects[k].hide_render for k in r['original'])
        powers.append([lamp.data.energy,cfg['range'],cfg['attenuation']['fadeStartFraction']])
    assert len([o for o in lamps if o.data.type=='POINT'])==29
    c=sc.cycles
    keys='max_bounces diffuse_bounces glossy_bounces transmission_bounces transparent_max_bounces seed'.split()
    settings={k:getattr(c,k) for k in keys}
    assert list(settings.values())==[10,6,5,8,48,31397] and not sc.render.use_simplify
    near.cameras=[]
    q=near.CloseCamera(sc,out)
    for k,v in settings.items():setattr(c,k,v)
    if backend=='cpu':
        assert sc.cycles.device=='CPU'
        gpu='CPU'
    else:gpu=device(sc)
    assert not c.use_denoising and c.use_light_tree and not c.use_adaptive_sampling
    sc.render.image_settings.exr_codec='NONE'
    sc.render.use_file_extension=True
    write(out/'lighting.json',dict(device=gpu,controls=sha(F),source=sha(solve.REF),world=geometry['world'],
         nodes=len(models),triangles=sum(counts),architecturalBlockers=len(blocking.objects),housings=len(added.objects),
         poweredPanes=0,points=powers,sun=[*axis,sun.data.energy,*sun.data.color,sun.data.angle],sky=sky,
         clip=[q.before,q.actual],settings=settings,driver=sha(Path(__file__)),adapter=sha(HERE.parent/'cycles.py')))
    return q,settings

def sample(out):
    doc=read(PROBE)
    assert all(doc[k]==v for k,v in read(F).items()) and sha(PROBE)==read(G1/'transport/job.json')['pins'][str(PROBE)]
    q,settings=setup(out,'optix')
    xyz=np.array([r['point'] for r in doc['sites']]+[[0.,100.,0.]])
    n=np.array([r['normal'] for r in doc['sites']]+[[0.,1.,0.]])
    rays,light,omega=q.trace(xyz,n,2048,np.random.default_rng(31397))
    sky=float(np.max(np.abs(light[-1]-doc['skyValue'])))
    sh=solve.project(n,rays,light,omega)
    mean=np.einsum('bi,bij->bj',basis(n),sh)
    direct=np.einsum('bs,bsi->bi',np.einsum('bi,bsi->bs',n,rays)*omega,light)/np.pi
    err=float(np.max(np.abs(mean-direct)))
    assert err<1.e-5 and sky<.0002 and np.isfinite(sh).all() and np.abs(sh).max()<=65504
    pairs=[float(np.linalg.norm(mean[j]-mean[j-1])) for j,r in enumerate(doc['sites']) if r['side']==-1]
    assert len(pairs)==8 and min(pairs)>0.
    cpu=read(G1/'transport/observation.json')
    assert settings==cpu['settings'] and cpu['rig']==doc['geometryKey']
    change=np.abs(cpu['E_over_pi']-mean[:-1])
    print('Open sky',sky,'anchor',err,'signed pairs',pairs,'mean/max vs CPU',change.mean(),change.max(),flush=True)
    write(out/'observation.json',dict(sky=sky,anchor=err,paired=pairs,mean=mean,mae=change.mean(),maximum=change.max(),
          control=sha(G1/'transport/observation.json'),probe=sha(PROBE),settings=settings))
    # One complete throwaway block checks the exact streaming OSL camera,
    # signed gradients, GPU peak, disk growth and throughput before entry.
    panel=np.load(W/'planes/sites.npy',mmap_mode='r')
    p=panel[np.linspace(0,len(panel)-1,8192).astype(int)].astype(float)
    norms=unit(p[:,3:])
    means=[]
    import time
    start=time.monotonic()
    for i,(rays,light,omega) in enumerate(q.batches(p[:,:3],norms,2048,np.random.default_rng(31397),256)):
        n=norms[256*i:256*(i+1)]
        sh=solve.project(n,rays,light,omega)
        assert np.isfinite(sh).all() and np.abs(sh).max()<=65504 and sh[:,0].min()>=0
        means.extend(np.einsum('bi,bij->bj',basis(n),sh))
    assert len(means)==8192 and np.max(means)>.05 and np.min(means)>-1.e-6
    write(out/'pilot.json',dict(seconds=time.monotonic()-start,blocks=1,sites=len(means),rays=q.probe_paths,
          percentiles=np.percentile(np.asarray(means)@solve.Y,[0,5,50,95,100]),clip=q.camera.clip_start))
    print('Pilot',read(out/'pilot.json'),flush=True)

def run(out,plan,start,stop,seed):
    admitted=read(W/'dgeo/admitted.json')
    assert admitted['driver']==sha(Path(__file__)) and admitted['blend']==sha(solve.REF)
    assert admitted['geometry']==sha(W/'dgeo/meta.json')
    assert admitted['rig']==sha(F) and admitted['solver']==sha(Path(solve.__file__))
    assert plan in admitted['jobs'] or read(W/plan/'plan.json')['supplement']==admitted['source']
    if plan in admitted['jobs']:assert sha(W/plan/'plan.json')==admitted['jobs'][plan]
    solve.setup=setup
    if plan=='microplan':micro_camera()
    solve.trace(out,plan,'cpu' if plan=='microplan' else 'optix','256',start,stop,seed)
    assert len(near.cameras)==1 and near.cameras[0].actual==near.cameras[0].camera.clip_start
    write(out/'complete.json',dict(driver=sha(Path(__file__)),lighting=sha(out/'lighting.json'),
           info=sha(out/'start.json'),blocks=sha(out/'timing.csv'),end=sha(out/'done.json')))

if __name__=='__main__':
    folder,job,*args=sys.argv[sys.argv.index('--')+1:]
    out=Path(folder)
    assert out.parent==W and out.resolve()==out
    dict(units=units,gap=gap_test,sample=sample,run=run)[job](out,*args)
