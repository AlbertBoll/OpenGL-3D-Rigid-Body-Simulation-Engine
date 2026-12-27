"""Cycles comparison and selected-design reference, read-only original blend."""
import bpy, numpy as np, math, sys, json
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'sponza_cinematic'))
from compose import OUT, look, write, load, group, new_obj, snap
from render import images
out,job,source=sys.argv[sys.argv.index('--')+1:]
out=Path(out)
doc=load(Path(source))

def point(sc,name,p,cfg):
    data=bpy.data.lights.new(name,'POINT')
    lamp=bpy.data.objects.new(name,data)
    sc.collection.objects.link(lamp)
    lamp.location=p
    lamp.visible_camera=False
    data.color=cfg['color']
    data.energy=4*math.pi*80*cfg['intensity']
    data.shadow_soft_size=0
    data.use_shadow=cfg['castShadows']
    data.use_nodes=True
    tree=data.node_tree
    attenuation=cfg['attenuation']
    assert attenuation['distance']=='Quadratic'
    fall=tree.nodes.new('ShaderNodeLightFalloff')
    fall.inputs['Strength'].default_value=1.
    fall.inputs['Smooth'].default_value=0.
    window=tree.nodes.new('ShaderNodeMapRange')
    window.interpolation_type='LINEAR'
    window.clamp=True
    window.inputs['From Min'].default_value=cfg['range']*attenuation['fadeStartFraction']
    window.inputs['From Max'].default_value=cfg['range']
    window.inputs['To Min'].default_value=1.
    window.inputs['To Max'].default_value=0.
    tree.links.new(tree.nodes.new('ShaderNodeLightPath').outputs['Ray Length'],window.inputs['Value'])
    gain=fall.outputs['Linear']
    for k in range(2):
        mul=tree.nodes.new('ShaderNodeMath')
        mul.operation='MULTIPLY'
        tree.links.new(gain,mul.inputs[0])
        tree.links.new(window.outputs[0],mul.inputs[1])
        gain=mul.outputs[0]
    tree.links.new(gain,tree.nodes['Emission'].inputs['Strength'])
    return lamp

def check_law():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc=bpy.context.scene
    sc.world=bpy.data.worlds.new('No world')
    sc.world.color=(0,0,0)
    sc.render.engine='CYCLES'
    sc.cycles.device='CPU'
    sc.cycles.samples=8
    sc.cycles.use_adaptive_sampling=False
    sc.cycles.use_denoising=False
    sc.cycles.max_bounces=0
    sc.render.resolution_x=sc.render.resolution_y=16
    sc.render.resolution_percentage=100
    sc.render.image_settings.file_format='OPEN_EXR'
    sc.render.image_settings.color_depth='32'
    sc.render.image_settings.color_mode='RGBA'
    sc.view_settings.view_transform='Raw'
    sc.view_settings.exposure=0
    bpy.ops.mesh.primitive_plane_add(size=10)
    m=bpy.data.materials.new('Unit Lambertian')
    m.use_nodes=True
    n=m.node_tree
    bsdf=n.nodes.new('ShaderNodeBsdfDiffuse')
    bsdf.inputs['Color'].default_value=(1,1,1,1)
    bsdf.inputs['Roughness'].default_value=0
    n.links.new(bsdf.outputs[0],n.nodes['Material Output'].inputs[0])
    bpy.context.object.data.materials.append(m)
    bpy.ops.object.camera_add(location=(0,0,2))
    sc.camera=bpy.context.object
    sc.camera.data.type='ORTHO'
    sc.camera.data.ortho_scale=.004
    rows=[]
    for row in doc['configs']['C']:
        cfg=row['light']
        lamp=point(sc,'Point',(0,0,1),cfg)
        for frac in (.095,.27,.53,.88,1.12):
            d=cfg['range']*frac
            lamp.location=(0,0,d)
            sc.render.filepath=str(out/f'card{len(rows)}.exr')
            bpy.ops.render.render(write_still=True)
            im=bpy.data.images.load(sc.render.filepath)
            mean=np.array(im.pixels[:]).reshape(-1,4)[:,:3].mean(axis=0)
            w=np.clip((1-frac)/(1-cfg['attenuation']['fadeStartFraction']),0,1)**2
            aim=np.array(cfg['color'])*(cfg['intensity']*80/math.pi/d*w)
            rows.append(dict(owner=row['index'],d=d,output=mean.tolist(),analytic=aim.tolist(),
                  error=float(np.max(abs(mean-aim)/np.maximum(aim,1.e-5)))))
        lamp.hide_render=True
    write(out/'units.json',rows)
    print('Maximum relative error',max(x['error'] for x in rows))
    assert max(x['error'] for x in rows)<.003

def replace(sc,config):
    if job in ('reference','bounce','rooms'):
        # The radial depth layers contain architecture only. Keep the full
        # replacement housings as blockers for the original sun and world.
        blocking=bpy.data.collections.new('Point blockers')
        for o in list(sc.objects):
            if o.type=='MESH' and not o.hide_render:
                blocking.objects.link(o)
        assert len(blocking.objects)>100
    added=group(sc,'Gameplay | '+config)
    for entry in doc['configs'][config]:
        number=str(entry['index']+1)
        for old in entry['original']:
            sc.objects[old].hide_render=True
        for part,tris in entry['geometry'].items():
            name=number+' '+part
            mesh=bpy.data.meshes.new(name)
            pts=np.array(tris).reshape(-1,3)
            mesh.from_pydata(pts.tolist(),[],np.arange(len(pts)).reshape(-1,3).tolist())
            mesh.update()
            obj=bpy.data.objects.new(name,mesh)
            added.objects.link(obj)
            m=bpy.data.materials.new(name)
            m.use_nodes=True
            sh=m.node_tree.nodes['Principled BSDF']
            rgb,metal,r=doc['finish'][part]
            sh.inputs['Base Color'].default_value=(*rgb,1)
            sh.inputs['Metallic'].default_value=metal
            sh.inputs['Roughness'].default_value=r
            if part=='Milk glass':
                sh.inputs['Emission Color'].default_value=(*entry['emission'],1)
                if entry['light']:
                    if job in ('bounce','rooms'):
                        # Incident primary rays are a solver camera. A live
                        # Point already supplies direct light at the receiver.
                        sh.inputs['Emission Strength'].default_value=0.
                    else:
                        ray=m.node_tree.nodes.new('ShaderNodeLightPath')
                        m.node_tree.links.new(ray.outputs['Is Camera Ray'],sh.inputs['Emission Strength'])
                    m.cycles.emission_sampling='NONE'
                else:
                    sh.inputs['Emission Strength'].default_value=1.
                    m.cycles.emission_sampling='FRONT'
            mesh.materials.append(m)
        if entry['light']:
            lamp=point(sc,'Lantern '+number,entry['position'],entry['light'])
            if job in ('reference','bounce','rooms'):
                lamp.data.use_shadow=True
                lamp.light_linking.blocker_collection=blocking
    if job in ('reference','bounce','rooms'):
        for o in list(blocking.objects):
            if o.hide_render:blocking.objects.unlink(o)
        assert all(obj.name not in blocking.objects for obj in added.objects)
        print('Point blockers',len(blocking.objects),'shell parts',len(added.objects),flush=True)

def open_control():
    path=OUT/'jobs/scene-night-final/Sponza Night Cinematic.blend'
    assert snap.digest(path)==doc['source']
    bpy.ops.wm.open_mainfile(filepath=str(path),load_ui=False,use_scripts=False)
    for im in bpy.data.images:
        if im.source=='FILE' and im.users:assert Path(bpy.path.abspath(im.filepath)).is_file(),im.filepath
    sc=bpy.context.scene
    sc.cycles.device='CPU'
    assert sc.view_settings.view_transform=='AgX' and abs(sc.view_settings.exposure-1.43)<1.e-5
    return sc

if job=='law':check_law()
elif job=='pair':
    for config in 'ABC':
        sc=open_control()
        if config!='A':replace(sc,config)
        keys=[]
        for name in ('Hanging lanterns','Floor lanterns'):
            p,t,lens=doc['detail'][name]
            key=config+' '+name
            data=bpy.data.cameras.new(key)
            data.lens=lens
            data.sensor_fit='HORIZONTAL'
            data.sensor_width=36
            new_obj(key,data,look(p,t),sc.collection)
            keys.append(key)
        images(sc,out,['cpu','OFF','672','32',*keys])
elif job=='reference':
    sc=open_control()
    replace(sc,'C')
    images(sc,out,['cpu','OFF','1920','96','Moon Court','Silk Arcade'])
elif job=='bounce':
    sys.path.insert(0,str(HERE))
    from bounce import measure
    sc=open_control()
    replace(sc,'C')
    measure(sc,doc,out,write)
elif job=='rooms':
    sys.path.insert(0,str(HERE))
    from bounce import rooms
    sc=open_control()
    replace(sc,'C')
    rooms(sc,doc,out,write)
else:raise ValueError(job)
