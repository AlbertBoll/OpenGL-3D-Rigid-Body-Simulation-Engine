"""Construct only the private LookDev scenes inside background Blender. World +Y is up."""
import bpy, sys, json, math, time, hashlib
import numpy as np
from pathlib import Path
from mathutils import Matrix, Vector, Quaternion
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
OUT=ROOT/'logs/pre_editor/sponza-cinematic'
BASE=ROOT/'runtime/Daylight/Blender/Sponza Base Daylight.blend'
DRAPES=OUT/'sources/intel'
sys.path.insert(0,str(HERE.parent/'irradiance_bake'))
import snapshot as snap
def write(p,obj):
    with p.open('x',encoding='utf-8') as f:json.dump(obj,f,indent=2)
def load(p):return json.loads(p.read_text(encoding='utf-8'))
def new_obj(name,data,matrix,group):
    o=bpy.data.objects.new(name,data)
    group.objects.link(o)
    o.matrix_world=matrix
    return o
def group(sc,name):
    g=bpy.data.collections.new(name)
    sc.collection.children.link(g)
    return g
def look(pos,target):
    z=(Vector(pos)-Vector(target)).normalized()
    x=Vector((0,1,0)).cross(z).normalized()
    y=z.cross(x)
    mat=Matrix([x,y,z]).transposed().to_4x4()
    mat.translation=Vector(pos)
    return mat
def set_input(tree,socket,value):
    for l in list(socket.links):tree.links.remove(l)
    if isinstance(value,bpy.types.NodeSocket):tree.links.new(value,socket)
    else:socket.default_value=value
def cloth_shader(name,base,normal,rm,p):
    m=bpy.data.materials.new('Velvet | '+name)
    m.use_nodes=True
    t=m.node_tree
    nn=snap.Nodes(t)
    def tex(path,role):
        n=nn.new('TexImage')
        n.image=bpy.data.images.load(str(path.resolve()),check_existing=True)
        n.image.colorspace_settings.name=role
        return n.outputs[0]
    shader=t.nodes['Principled BSDF']
    color=nn.vector('MULTIPLY',tex(base,'sRGB'),tuple(p['tints'][name]))
    nn.connect(shader.inputs['Base Color'],color)
    sep=nn.new('SeparateXYZ')
    nn.connect(sep.inputs[0],tex(rm,'Non-Color'))
    rough=nn.operation('MAXIMUM',sep.outputs['Y'],p['cloth_roughness'])
    nn.connect(shader.inputs['Roughness'],rough)
    shader.inputs['Metallic'].default_value=0
    shader.inputs['Sheen Weight'].default_value=p['sheen']
    shader.inputs['Sheen Roughness'].default_value=.55
    nn.connect(shader.inputs['Sheen Tint'],color)
    shader.inputs['IOR'].default_value=1.46
    baseNormal=nn.new('NewGeometry').outputs['Normal']
    perturbed=nn.perturbed_normal(tex(normal,'Non-Color'),'PositiveY',p['weave'],baseNormal)
    nn.connect(shader.inputs['Normal'],perturbed)
    trans=nn.new('BsdfTranslucent')
    nn.connect(trans.inputs['Color'],color)
    nn.connect(trans.inputs['Normal'],perturbed)
    mix=nn.new('MixShader')
    mix.name='Woven transmission'
    mix.inputs[0].default_value=p['thin']
    nn.connect(mix.inputs[1],shader.outputs[0])
    nn.connect(mix.inputs[2],trans.outputs[0])
    set_input(t,t.nodes['Material Output'].inputs[0],mix.outputs[0])
    return m
def add_curtains(sc,p):
    # Same mesh translator and geT/geB construction as the base. Keep the Y-up alignment.
    data=load(DRAPES/'local.gltf')
    group_c=group(sc,'Intel | Colorful Curtains')
    for key,meta in load(DRAPES/'selection.json')['files'].items():
        assert snap.digest(Path(meta['reused']) if 'reused' in meta else DRAPES/key)==meta['sha256'],key
    buf=(DRAPES/data['buffers'][0]['uri']).read_bytes()
    def array(idx):
        a=data['accessors'][idx]
        b=data['bufferViews'][a['bufferView']]
        assert not a.get('normalized') and 'sparse' not in a and b['buffer']==0
        dt=np.dtype({5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}[a['componentType']])
        w=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4)[a['type']]
        return np.ndarray((a['count'],w),dtype=dt,buffer=buf,offset=b.get('byteOffset',0)+a.get('byteOffset',0),
                          strides=(b.get('byteStride',w*dt.itemsize),dt.itemsize))
    def img(desc):return DRAPES/data['images'][data['textures'][desc['index']]['source']]['uri']
    mats=[bpy.data.materials['metal_door']]
    for g in data['materials'][1:]:
        spec=g['pbrMetallicRoughness']
        base=img(spec['baseColorTexture'])
        mats.append(cloth_shader(base.name.split('_')[2],base,img(g['normalTexture']),img(spec['metallicRoughnessTexture']),p))
    audit=[]
    for node in data['nodes']:
        assert 'children' not in node and 'matrix' not in node
        rot=node.get('rotation',[0,0,0,1])
        mat=Matrix.LocRotScale(Vector(node['translation']),Quaternion((rot[3],*rot[:3])).normalized(),Vector(node.get('scale',[1]*3)))
        for j,prim in enumerate(data['meshes'][node['mesh']]['primitives']):
            attr={k:array(v) for k,v in prim['attributes'].items()}
            uv=attr['TEXCOORD_0'].copy()
            uv[:,1]=1-uv[:,1]
            key=node['name']
            assert prim.get('mode',4)==4 and np.isfinite(uv).all() and np.all(np.abs(attr['TANGENT'][:,3])==1)
            mesh=snap.mesh_data(key,attr['POSITION'],array(prim['indices']),uv,attr['NORMAL'],attr['TANGENT'])
            mesh.materials.append(mats[prim['material']])
            item=new_obj(key,mesh,mat,group_c)
            item.hide_render=key in p.get('exclude',[])
            audit.append(dict(key=item.name,slot=mats[prim['material']].name,faces=len(mesh.polygons),verts=len(mesh.vertices),
                 uvRange=[uv.min(0).tolist(),uv.max(0).tolist()],tangentSigns=np.unique(attr['TANGENT'][:,3],return_counts=True)[1].tolist(),
                 colorRange=[float(attr['COLOR_0'].min()),float(attr['COLOR_0'].max())] if 'COLOR_0' in attr else None))
    return audit

def materials(sc,p):
    for m in list(bpy.data.materials):
        if not m.use_nodes:continue
        t=m.node_tree
        shader=t.nodes.get('Principled BSDF')
        if not shader:continue
        nn=snap.Nodes(t)
        if m.name not in ('wood_door_01','metal_door'):
            set_input(t,shader.inputs['Metallic'],0.)
        if m.name in p.get('reflectance',{}):
            gain=p['reflectance'][m.name]
            base=shader.inputs['Base Color']
            raw=base.links[0].from_socket
            set_input(t,base,nn.vector('MINIMUM',nn.vector('SCALE',raw,gain),(.83,.83,.83)))
        if m.name in p.get('roughness',{}):
            scale,bias,minimum=p['roughness'][m.name]
            r=shader.inputs['Roughness']
            orig=r.links[0].from_socket
            set_input(t,r,nn.operation('MAXIMUM',nn.operation('ADD',nn.operation('MULTIPLY',orig,scale),bias),minimum))
        if m.name=='glass':
            shader.inputs['Roughness'].default_value=.055
            shader.inputs['Base Color'].default_value=(.005,.008,.013,1)
        if m.name in ('lamp_glass_01','light_bulb'):
            set_input(t,shader.inputs['Emission Strength'],0.)
            set_input(t,shader.inputs['Base Color'],(.22,.205,.17,1))
            set_input(t,shader.inputs['Roughness'],.29)
            set_input(t,shader.inputs['Alpha'],1.)
        if m.name=='dirt_decal':
            set_input(t,shader.inputs['Roughness'],.84)
    for o in sc.objects:
        if o.name.startswith('master_material'):o.hide_render=True

def share_scalar_channels(sc):
    folder=OUT/'scalar'
    records=load(folder/'channels.json')
    seen=set()
    for m in list(bpy.data.materials):
        name='fabric' if m.name.startswith('Velvet | ') else m.name
        if name not in records:continue
        r=records[name]
        t=m.node_tree
        tex,=[n for n in t.nodes if n.type=='TEX_IMAGE' and n.image and 'Roughness' in n.image.name]
        oldpath=Path(bpy.path.abspath(tex.image.filepath)).resolve()
        assert snap.digest(oldpath)==r['sourceHash']
        sheet=folder/r['sheet']
        assert snap.digest(sheet)==r['sheetHash']
        tex.image=bpy.data.images.load(str(sheet),check_existing=True)
        tex.image.colorspace_settings.name='Non-Color'
        tex.label='Roughness | '+'RGB'[r['index']]
        split,=[l.to_node for l in tex.outputs[0].links if l.to_node.type=='SEPXYZ' and l.to_node.outputs[1].is_linked]
        old=split.outputs[1]
        for link in list(old.links):
            set_input(t,link.to_socket,split.outputs[r['index']])
        seen.add(name)
    assert seen==set(records),seen^set(records)

def layout(tree):
    # Place the attached nodes in dependency columns for editing in the Shader Editor.
    depth={}
    def walk(n,d):
        if depth.get(n,-1)>=d:return
        depth[n]=d
        for socket in n.inputs:
            for link in socket.links:walk(link.from_node,d+1)
    for n in tree.nodes:
        if n.type in ('OUTPUT_MATERIAL','OUTPUT_WORLD'):walk(n,0)
    offsets={}
    for n,d in depth.items():
        n.location=(440-320*d,offsets.get(d,340))
        offsets[d]=n.location.y-{'TEX_IMAGE':440,'BSDF_PRINCIPLED':705,'NEW_GEOMETRY':430,'ATTRIBUTE':290}.get(n.type,275)
    for n in list(tree.nodes):
        if n not in depth:tree.nodes.remove(n)

def pendants(sc,p):
    if not p.get('pendants'):return []
    prefix='lamps_1stfloor_00'
    original=[o for o in sc.objects if o.name.startswith(prefix)]
    assert len(original)==3
    group_p=group(sc,'Cinematic | Fountain pendants')
    dg=bpy.context.evaluated_depsgraph_get()
    info=[]
    for j,(x,z) in enumerate(p['pendants']):
        hit,pt,n,idx,obj,_=sc.ray_cast(dg,Vector((x,3.07,z)),Vector((0,1,0)),distance=2.3)
        assert hit and pt.y>3.55 and not obj.name.startswith(prefix),(hit,pt,obj)
        for o in original:
            copy=o.copy()
            copy.name='Fountain %d | '%(j+1)+o.active_material.name
            group_p.objects.link(copy)
            copy.location=pt
        info.append(dict(attachment=list(pt),surface=obj.name))
    for o in original:o.hide_render=True
    bpy.context.view_layer.update()
    return info

def sources(sc,p):
    # Each actual four-pane lantern is one source. No bulb, point proxy or lamp fill.
    owners=[]
    for o in list(sc.objects):
        if o.type!='MESH' or o.hide_render or o.active_material.name!='lamp_glass_01':continue
        vertices=[o.matrix_world@v.co for v in o.data.vertices]
        ctr=sum(vertices,Vector())/len(vertices)
        role='upper' if ctr.y>6 else 'lion' if ctr.x<-12 else 'gate' if ctr.x>12 else 'lower'
        area=0
        for f in o.data.polygons:
            v=[vertices[i] for i in f.vertices]
            area+=(v[1]-v[0]).cross(v[2]-v[0]).length*.5
        assert len(o.data.polygons)==8
        power=p['panes'][role]
        if role=='lion' and ctr.z<0:power*=p.get('pendant_ratio',1.)
        color=p['warm'][role]
        if power:
            # Diffusing glass, emitting both ways. Light is sampled on the actual faces.
            m=bpy.data.materials.new('Opal | '+o.name)
            m.use_nodes=True
            sh=m.node_tree.nodes['Principled BSDF']
            sh.inputs['Base Color'].default_value=(.27,.21,.15,1)
            sh.inputs['Roughness'].default_value=.4
            sh.inputs['Emission Color'].default_value=(*color,1)
            sh.inputs['Emission Strength'].default_value=power
            m.cycles.emission_sampling='FRONT_BACK'
            o.material_slots[0].link='OBJECT'
            o.material_slots[0].material=m
        owners.append(dict(pane=o.name,centroid=list(ctr),area=area,role=role,Le=[power*k for k in color]))
    assert len(owners)==22+max(0,len(p.get('pendants',[]))-1),len(owners)
    lamp=sc.objects['Daylight sun']
    lamp.name='Moon | key' if p['time']=='Night' else 'Sun | key'
    lamp.matrix_world=look(Vector(p['toward'])*24,(0,0,0))
    lamp.data.energy=p['beam']
    lamp.data.color=p['beamColor']
    lamp.data.angle=math.radians(p['diameter'])
    lamp.data.use_nodes=False
    sc.world=bpy.data.worlds.new('Open sky | '+p['time'])
    sc.world.use_nodes=True
    sky=sc.world.node_tree.nodes['Background']
    sky.inputs['Color'].default_value=(*p['sky'],1)
    sky.inputs['Strength'].default_value=p['dome']
    return owners
def tune(sc,p):
    sc.name='Sponza '+p['time']+' Cinematic'
    sc.render.engine='CYCLES'
    sc.use_nodes=False
    sc.render.use_compositing=sc.render.use_sequencer=False
    sc.render.film_transparent=False
    sc.render.resolution_percentage=100
    sc.render.resolution_x=1920
    sc.render.resolution_y=1080
    sc.render.pixel_aspect_x=sc.render.pixel_aspect_y=1
    sc.render.use_persistent_data=True
    sc.display_settings.display_device='sRGB'
    sc.view_settings.view_transform=p['display']
    sc.view_settings.look=p['look']
    sc.view_settings.exposure=p['ev']
    sc.view_settings.gamma=1
    sc.view_settings.use_curve_mapping=False
    sc.render.dither_intensity=0
    c=sc.cycles
    c.samples=p.get('samples',384)
    c.use_adaptive_sampling=False
    c.seed=31397
    c.use_animated_seed=False
    c.use_light_tree=True
    c.max_bounces=10
    c.diffuse_bounces=6
    c.glossy_bounces=5
    c.transmission_bounces=8
    c.transparent_max_bounces=48
    c.sample_clamp_direct=c.sample_clamp_indirect=c.blur_glossy=c.light_sampling_threshold=0
    c.pixel_filter_type='BLACKMAN_HARRIS'
    c.filter_width=1.38
    c.use_denoising=True
    c.denoiser='OPENIMAGEDENOISE'
    c.denoising_use_gpu=False
    c.denoising_input_passes='RGB_ALBEDO_NORMAL'
    sc.render.use_simplify=False
    sc.render.image_settings.file_format='OPEN_EXR'
    sc.render.image_settings.color_depth='32'
    sc.render.image_settings.color_mode='RGB'
    sc.render.image_settings.exr_codec='ZIP'
    sc.render.filepath='//Renders/'+p['time']+'_'
    cameras=group(sc,'Cinematic | Cameras')
    for k,(pos,target,focal,shift) in p['cameras'].items():
        data=bpy.data.cameras.new(k)
        data.sensor_fit='HORIZONTAL'
        data.sensor_width=36.
        data.lens=focal
        data.clip_start=.025
        data.clip_end=500
        data.shift_y=shift
        new_obj(k,data,look(pos,target),cameras)
    sc.camera=sc.objects[p['primary']]
    for area in bpy.context.screen.areas:
        if area.type=='VIEW_3D':
            area.spaces.active.region_3d.view_perspective='CAMERA'
            area.spaces.active.overlay.show_overlays=False
            area.spaces.active.shading.type='SOLID'
def main():
    out,recipe,*args=sys.argv[sys.argv.index('--')+1:]
    out=Path(out)
    p=load(HERE/'recipes'/(recipe+'.json'))
    write(out/'recipe.json',p)
    assert snap.digest(BASE)==p['base']
    bpy.ops.wm.open_mainfile(filepath=str(BASE),load_ui=False,use_scripts=False)
    sc=bpy.context.scene
    bpy.context.preferences.filepaths.save_version=0
    materials(sc,p)
    curtain=add_curtains(sc,p) if p['curtains'] else []
    attached=pendants(sc,p)
    owners=sources(sc,p)
    sys.path.insert(0,str(HERE))
    import fixtures
    fixtures.stage(sc,p,owners)
    if p.get('pack'):share_scalar_channels(sc)
    tune(sc,p)
    bpy.context.view_layer.update()
    for record in curtain:
        o=sc.objects[record['key']]
        box=[o.matrix_world@Vector(v) for v in o.bound_box]
        record['bounds']=[[fn(v[i] for v in box) for i in range(3)] for fn in [min,max]]
    write(out/'build.json',dict(owners=owners,curtains=curtain,pendants=attached,fixtures=snap.digest(Path(fixtures.__file__)),snapshot=snap.digest(Path(snap.__file__)),
          cameras={o.name:[list(r) for r in o.matrix_world] for o in sc.objects if o.type=='CAMERA'},
          triangles=sum(len(o.data.loop_triangles) for o in sc.objects if o.type=='MESH' and not o.hide_render)))
    if 'save' in args:
        path=out/(sc.name+'.blend')
        assert not path.exists()
        for obj in sc.objects:
            if obj.hide_render:obj.hide_set(True)
        sc['Research']='LookDev-1. Editable in metres with Y up. Keep the relative texture paths.'
        sc['Sources']='Intel Sample Library, 2022. CC BY 4.0. See sources/intel/credits_license.txt and research review.'
        sc['Setup']=recipe
        for mat in [*bpy.data.materials,sc.world]:
            if mat.use_nodes:layout(mat.node_tree)
        bpy.ops.file.make_paths_absolute()
        bpy.ops.outliner.orphans_purge(do_recursive=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(path),compress=True,relative_remap=True)
        print('Saved',path,snap.digest(path))
    else:
        sys.path.insert(0,str(HERE))
        import render
        render.images(sc,out,args)
if __name__=='__main__':main()
