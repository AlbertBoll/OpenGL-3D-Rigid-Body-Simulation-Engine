"""Single diagnostic crop from the retained Silk Arcade control. Never used for lighting generation."""
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
if '--' in sys.argv:
    from night import *
    output=Path(sys.argv[-1])
    ns=adapter(output)
    ns['job']='reference'
    sc=ns['open_control']()
    ns['replace'](sc,'C')
    assert len(bpy.data.collections['Point blockers'].objects)==349 and len(bpy.data.collections['Gameplay | C'].objects)==87
    key='Silk Arcade'
    source=G1/'reference'/(key+'.json')
    baseline=read(source)
    sc.camera=sc.objects[key]
    bpy.context.view_layer.update()
    cam=sc.camera.data
    assert np.array_equal([list(r) for r in sc.camera.matrix_world],baseline['matrix'])
    assert cam.lens==baseline['lens'] and cam.shift_y==baseline['shiftY'] and cam.sensor_width==baseline['sensor']
    r=sc.render
    w,h=baseline['dims']
    assert (w,h)==(1920,1080)
    r.resolution_x,r.resolution_y=w,h
    r.resolution_percentage=100
    r.use_simplify=False
    c=sc.cycles
    c.texture_limit_render='OFF'
    assert c.device=='CPU' and c.seed==baseline['seed'] and [c.max_bounces,c.diffuse_bounces,c.glossy_bounces]==baseline['depth']
    assert c.transmission_bounces==8 and c.transparent_max_bounces==48
    c.samples=256
    c.use_adaptive_sampling=False
    c.use_denoising=False
    left,top,right,bottom=1120,880,1280,1000
    r.use_border=True
    r.use_crop_to_border=True
    r.border_min_x,r.border_max_x=(left+.125)/w,(right+.125)/w
    r.border_min_y,r.border_max_y=(h-bottom+.125)/h,(h-top+.125)/h
    layer=bpy.context.view_layer
    for name in ('diffuse','glossy','transmission'):
        for kind in ('direct','indirect','color'):setattr(layer,'use_pass_'+name+'_'+kind,True)
    layer.use_pass_emit=True
    r.image_settings.file_format='OPEN_EXR_MULTILAYER'
    r.image_settings.color_depth='32'
    r.image_settings.exr_codec='ZIP'
    path=output/'paving.exr'
    assert not path.exists()
    r.filepath=str(path)
    assert bpy.ops.render.render(write_still=True)=={'FINISHED'}
    write(output/'crop.json',dict(control=sha(source),rig=sha(F),file=sha(path),camera=key,bounds=[left,top,right,bottom],
          full=[w,h],spp=c.samples,seed=c.seed,device=c.device,denoised=c.use_denoising,adaptive=c.use_adaptive_sampling))
else:
    from batch import *
    key=sys.argv[1]
    assert key.startswith('arcade') and key.isalnum()
    admitted=G/'admitted.json'
    assert all(sha(p)==read(admitted)['pins'][str(p)] for p in drivers)
    src=read(G/'source.json')
    assert sha(G/'input.gescene')==src['sourceScene'] and sha(G1/'rig/fixtures.json')==src['rig']
    for uri,h in src['inputs'].items():assert uri.startswith('project://Assets/') and sha(show/uri[10:])==h
    installed=show/'Assets/Scenes/Showcase/Sponza Night Gameplay.gescene'
    assert sha(installed)==read(W/'package01/package.json')['scene']==read(W/'install01/installed.json')['current']
    control=G1/'reference/Silk Arcade.json'
    assert sha(control.with_suffix('.exr'))==read(control)['linear']
    job(key,blend(Path(__file__),W/key),[*drivers,Path(__file__),G/'input.gescene',control,installed,admitted],'trial',pending=14*M)
    print(read(W/key/'crop.json'))
