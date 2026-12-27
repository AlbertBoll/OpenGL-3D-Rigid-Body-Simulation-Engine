"""Render native linear and display pairs, or cheaper Cycles test frames. No image edits."""
import bpy, sys, json, time
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from compose import OUT, write, snap
def images(sc,out,options,control=None):
    device,tex,width,spp,*shots=options
    width=int(width)
    c=sc.cycles
    c.samples=int(spp)
    if device=='optix':
        pref=bpy.context.preferences.addons['cycles'].preferences
        pref.compute_device_type='OPTIX'
        pref.refresh_devices()
        for d in pref.devices:
            d.use=d.type=='OPTIX' and '3070' in d.name
            print('Device',d.name,d.type,d.use,flush=True)
        assert sum(d.use for d in pref.devices)==1
        c.device='GPU'
    else:
        assert device=='cpu'
        c.device='CPU'
    sc.render.resolution_x=width
    sc.render.resolution_y=width*9//16
    sc.render.use_simplify=tex!='OFF'
    c.texture_limit_render=tex
    if width<1920:
        c.max_bounces=7
        c.glossy_bounces=min(c.glossy_bounces,3)
    for name in shots:
        start=time.monotonic()
        sc.camera=sc.objects[name]
        key=control or name
        assert sc.camera.type=='CAMERA' and not (out/(key+'.png')).exists()
        bpy.context.view_layer.update()
        setup=dict(camera=name,control=control,matrix=[list(r) for r in sc.camera.matrix_world],
          lens=sc.camera.data.lens,shiftY=sc.camera.data.shift_y,sensor=sc.camera.data.sensor_width,
          shiftX=sc.camera.data.shift_x,fit=sc.camera.data.sensor_fit,
          transform=sc.view_settings.view_transform,look=sc.view_settings.look,ev=sc.view_settings.exposure,
          dims=[width,sc.render.resolution_y],device=device,texture=tex,spp=c.samples,seed=c.seed,
          depth=[c.max_bounces,c.diffuse_bounces,c.glossy_bounces],denoise=c.denoiser,driver=snap.digest(Path(__file__)))
        print('RENDER',setup,flush=True)
        bpy.ops.render.render()
        im=bpy.data.images['Render Result']
        fmt=sc.render.image_settings
        if width==1920 or 'control' in out.name:
            fmt.file_format='OPEN_EXR'
            fmt.color_depth='32'
            fmt.color_mode='RGB'
            fmt.exr_codec='ZIP'
            im.save_render(str(out/(key+'.exr')),scene=sc)
            setup['linear']=snap.digest(out/(key+'.exr'))
        fmt.file_format='PNG'
        fmt.color_depth='16' if width==1920 else '8'
        fmt.color_mode='RGB'
        fmt.compression=20
        im.save_render(str(out/(key+'.png')),scene=sc)
        setup['display']=snap.digest(out/(key+'.png'))
        setup['seconds']=time.monotonic()-start
        write(out/(key+'.json'),setup)
        print('FRAME',key,setup['seconds'],flush=True)
if __name__=='__main__':
    out,label,*params=sys.argv[sys.argv.index('--')+1:]
    scene,=list((OUT/'jobs'/label).glob('*.blend'))
    bpy.ops.wm.open_mainfile(filepath=str(scene),load_ui=False,use_scripts=False)
    for im in bpy.data.images:
        if im.source=='FILE' and im.users:
            assert Path(bpy.path.abspath(im.filepath)).is_file(),im.filepath
    write(Path(out)/'input.json',dict(path=str(scene),sha=snap.digest(scene)))
    images(bpy.context.scene,Path(out),params)
