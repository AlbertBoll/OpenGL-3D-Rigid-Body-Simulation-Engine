"""Four missing review controls, never used as inputs to production lighting."""
import sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
SHOTS=['Lion relief','Floor lanterns','Hanging lanterns','Grazing paving']
if '--' in sys.argv:
    from night import *
    from mathutils import Quaternion
    import time
    output=Path(sys.argv[-1])
    ns=adapter(output)
    ns['job']='reference'
    sc=ns['open_control']()
    ns['replace'](sc,'C')
    assert len(bpy.data.collections['Point blockers'].objects)==349 and len(bpy.data.collections['Gameplay | C'].objects)==87
    lamps=[o for o in sc.objects if o.type=='LIGHT' and not o.hide_render and o.data.energy]
    assert len(lamps)==30 and sum(o.data.type=='POINT' and o.data.use_shadow for o in lamps)==29
    scene=read(W/'dgeo/input.gescene')
    assert scene['sceneId']=='96dcf5ea39ca73fb'
    views={x['name']:x for x in scene['entities'] if 'camera' in x}
    baseline=read(G1/'reference/Moon Court.json')
    c=sc.cycles
    sc.render.resolution_percentage=100
    sc.render.resolution_x,sc.render.resolution_y=960,540
    sc.render.use_simplify=False
    c.texture_limit_render='OFF'
    c.samples=baseline['spp']
    assert c.device=='CPU' and c.denoiser==baseline['denoise'] and c.seed==baseline['seed']
    assert [c.max_bounces,c.diffuse_bounces,c.glossy_bounces]==baseline['depth']
    assert c.transmission_bounces==8 and c.transparent_max_bounces==48 and c.samples==96
    fmt=sc.render.image_settings
    fmt.file_format='OPEN_EXR'
    fmt.color_depth='32'
    fmt.color_mode='RGB'
    fmt.exr_codec='ZIP'
    for name in SHOTS:
        assert not (output/(name+'.exr')).exists() and name not in sc.objects
        row=views[name]
        view=row['camera']
        data=bpy.data.cameras.new(name)
        data.sensor_fit='HORIZONTAL'
        data.sensor_width=36
        data.lens=36*9/(32*math.tan(math.radians(view['verticalFovDegrees'])*.5))
        data.clip_start=view['nearPlane']
        data.clip_end=view['farPlane']
        data.shift_y=view['shiftY']*9/16
        cam=bpy.data.objects.new(name,data)
        sc.collection.objects.link(cam)
        cam.location=row['transform']['position']
        x,y,z,w=row['transform']['rotationXYZW']
        cam.rotation_mode='QUATERNION'
        cam.rotation_quaternion=Quaternion((w,x,y,z))
        sc.camera=cam
        bpy.context.view_layer.update()
        transform=sc.view_settings
        assert transform.view_transform==view['toneMapping']=='AgX' and abs(transform.exposure-view['exposureEV'])<1.e-5
        start=time.monotonic()
        assert bpy.ops.render.render()=={'FINISHED'}
        exr=output/(name+'.exr')
        bpy.data.images['Render Result'].save_render(str(exr),scene=sc)
        rec=dict(camera=name,matrix=[list(r) for r in cam.matrix_world],lens=data.lens,shiftY=data.shift_y,
           sensor=data.sensor_width,shiftX=data.shift_x,fit=data.sensor_fit,
           transform=transform.view_transform,look=transform.look,ev=transform.exposure,
           dims=[sc.render.resolution_x,sc.render.resolution_y],device='cpu',texture='OFF',spp=c.samples,seed=c.seed,
           depth=[c.max_bounces,c.diffuse_bounces,c.glossy_bounces],denoise=c.denoiser,
           driver=sha(Path(__file__)),linear=sha(exr),seconds=time.monotonic()-start,rig=sha(F),
           scene=sha(W/'dgeo/input.gescene'),control=sha(G1/'reference/Moon Court.json'))
        write(output/(name+'.json'),rec)
        print('VIEW',name,rec['seconds'],rec['linear'],flush=True)
else:
    from batch import *
    key=sys.argv[1]
    assert key.startswith('controls') and key.isalnum()
    check()
    prior=read(G1/'reference/job.json')['pins']
    for k,v in prior.items():
        if Path(k).name in ['fixtures.json','blender.exe']:assert sha(Path(k))==v
    cmd=blend(Path(__file__),W/key)
    job(key,cmd,[*drivers,Path(__file__),G/'input.gescene',G1/'reference/Moon Court.json'],'trial',pending=48*M)
    for name in SHOTS:
        meta=read(W/key/(name+'.json'))
        assert sha(W/key/(name+'.exr'))==meta['linear'] and meta['rig']==sha(G1/'rig/fixtures.json')
        print(name,meta['seconds'],meta['linear'],flush=True)
