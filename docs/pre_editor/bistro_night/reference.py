"""Independent scene-linear reference and world geometry export. No changes to source assets."""
import sys,math,struct
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).parent))
from paths import *
import bpy,numpy as np
sys.path.insert(0,str(root/'tools/directional_lightmap'))
from bake import LightmapSnapshot
from snapshot import transform
def export(snap,out):
    rows=[]
    mats={}
    first=0
    with (out/'triangles.bin').open('xb') as f:
        for obj in snap.geometry:
            owner=obj['bakeOwner']
            uri=obj.material_slots[0].material['sourceUri']
            r=snap.entities[owner]['modelInstance']['model']
            key=next(key for key,mesh,_,_ in snap.model(r['uri'],r['id']) if mesh==obj.data)
            m=obj.data
            ix=np.empty(len(m.loops),np.int32)
            m.loops.foreach_get('vertex_index',ix)
            v=np.empty((len(m.vertices),3),np.float32)
            m.vertices.foreach_get('co',v.ravel())
            p=v[ix]
            p[p==0]=0
            digest=hashlib.sha256(p.tobytes()).hexdigest()
            mat=np.array(obj.matrix_world)
            assert np.linalg.det(mat[:3,:3])>0
            data=np.empty((len(ix),8),np.float32)
            data[:,:3]=p@mat[:3,:3].T+mat[:3,3]
            n=np.empty_like(p)
            m.corner_normals.foreach_get('vector',n.ravel())
            n=n@np.linalg.inv(mat[:3,:3])
            data[:,3:6]=n/np.maximum(1.e-10,np.linalg.norm(n,axis=-1,keepdims=True))
            uv=np.empty((len(ix),2),np.float32)
            m.uv_layers[0].uv.foreach_get('vector',uv.ravel())
            data[:,6:]=uv
            data.tofile(f)
            count=len(ix)//3
            assert np.isfinite(data).all()
            rows.append(dict(owner=owner,key=key,first=first,count=count,hash=digest,mat=mats.setdefault(uri,len(mats))))
            first+=count
    write(out/'mesh.json',dict(rows=rows,mats=list(mats),count=first,inputs=snap.inputs,counts=dict(snap.counts),sha=sha(out/'triangles.bin')))
    print('Geometry',len(rows),len(mats),first,flush=True)

def render(snap,out,cams,spp,depth):
    s=snap.scene
    s.render.engine='CYCLES'
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='OPTIX'
    prefs.refresh_devices()
    for dev in prefs.devices:dev.use=dev.type=='OPTIX' and 'RTX 3070' in dev.name
    enabled=[dev.name for dev in prefs.devices if dev.use]
    assert len(enabled)==1
    s.cycles.device='GPU'
    s.render.resolution_x,s.render.resolution_y=1920,1080
    s.render.resolution_percentage=100
    s.render.pixel_aspect_x=s.render.pixel_aspect_y=1
    s.render.use_persistent_data=True
    s.render.film_transparent=False
    s.world.cycles.sampling_method='NONE'
    s.cycles.seed=42
    s.cycles.samples=spp
    s.cycles.max_bounces=s.cycles.diffuse_bounces=s.cycles.glossy_bounces=depth
    s.cycles.transparent_max_bounces=64
    s.cycles.use_denoising=True
    s.cycles.denoiser='OPENIMAGEDENOISE'
    s.cycles.use_adaptive_sampling=False
    s.cycles.pixel_filter_type='BOX'
    s.cycles.sample_clamp_direct=s.cycles.sample_clamp_indirect=0
    s.cycles.blur_glossy=0
    s.render.image_settings.exr_codec='ZIP'
    s.view_settings.view_transform='AgX'
    s.view_settings.look='None'
    s.view_settings.gamma=1
    s.display_settings.display_device='sRGB'
    s.render.dither_intensity=0
    camera=bpy.data.cameras.new('Registration')
    camera.sensor_fit='VERTICAL'
    camera.sensor_height=24
    c=bpy.data.objects.new('Registration',camera)
    s.collection.objects.link(c)
    s.camera=c
    write(out/'run.json',dict(blender=bpy.app.version_string,build=bpy.app.build_hash.decode(),gpu=enabled,inputs=snap.inputs,
        counts=dict(snap.counts),size=[1920,1080],spp=spp,bounces=depth,seed=42,cameras=cams,script=sha(Path(__file__))))
    for name,pose in cams.items():
        room(2)
        c.matrix_world=transform(dict(scale=[1,1,1],position=pose['position'],rotationXYZW=pose['rotationXYZW']))
        camera.clip_start,camera.clip_end=.08,1000
        camera.lens=12/math.tan(math.radians(pose['fov'])/2)
        bpy.context.view_layer.update()
        t=time.monotonic()
        s.view_settings.exposure=pose['ev']
        s.render.filepath=str(out/(name+'.exr'))
        s.render.image_settings.file_format='OPEN_EXR'
        s.render.image_settings.color_depth='32'
        s.render.image_settings.color_mode='RGB'
        bpy.ops.render.render(write_still=True)
        s.render.image_settings.file_format='PNG'
        s.render.image_settings.color_mode='RGB'
        s.render.image_settings.color_depth='8'
        bpy.data.images['Render Result'].save_render(str(out/(name+'.png')),scene=s)
        print('Rendered',name,time.monotonic()-t,flush=True)
    s.render.use_persistent_data=False

def main(tag,action,*args):
    out=lab/tag
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap=LightmapSnapshot(assets/'GEngine Showcase.geproject',day if action in ('geometry','study') else assets/args[0])
    if action=='study':
        path=lab/args[0]
        snap.doc=read(path)
        snap.entities={e['id']:e for e in snap.doc['entities']}
        snap.inputs={'study':sha(path)}
    if action=='geometry':
        snap.doc=layout()
        if variant:snap.inputs['layout']=sha(lab/'layout.json')
        snap.entities={e['id']:e for e in snap.doc['entities']}
        snap.doc['view']={}
    snap.build()
    print('Translated',snap.counts,flush=True)
    assert not snap.excluded and snap.counts['lights']==0 and snap.scene.world.node_tree.nodes['Background'].inputs['Color'].default_value[:3]==(0,0,0)
    if action=='geometry':export(snap,out)
    else:render(snap,out,read(lab/args[1]),int(args[2]),int(args[3]))
main(*sys.argv[sys.argv.index('--')+1:])
