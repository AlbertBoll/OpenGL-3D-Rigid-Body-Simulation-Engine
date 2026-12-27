"""Build the isolated GEngine project from frozen Day inputs. Run once in a new root."""
import collections, hashlib, json, math, os, struct, sys, shutil
from copy import deepcopy
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.spatial.transform import Rotation

ROOT=Path(__file__).resolve().parents[2]
LOG=ROOT/'logs/pre_editor'
REF=LOG/'sponza-cinematic'
BRIDGE=LOG/'cinematic-2a'
WORK=LOG/'cinematic-day'
SOURCE=BRIDGE/'jobs/source02'
SHOW=Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
PROJECT=ROOT/'runtime/DayCinematic'
NAME='Sponza Day Cinematic'
PROJECT_FILE=PROJECT/(NAME+'.geproject')
SCENE=PROJECT/'Assets/Scenes'/(NAME+'.gescene')
def require(condition,msg):
    if not condition:raise RuntimeError(msg)
def inputs(path):
    return json.loads(path.read_bytes())
def digest(data):
    return hashlib.sha256(data).hexdigest()
def sha(p):
    return digest(p.read_bytes())
def packed(x):
    return (json.dumps(x,ensure_ascii=True,allow_nan=False,separators=(',',':'))+'\n').encode()
def put(p,content):
    p.parent.mkdir(parents=True,exist_ok=True)
    data=packed(content) if not isinstance(content,(bytes,bytearray)) else content
    if p.exists():
        require(p.read_bytes()==data,'Refusing to replace '+str(p))
    else:
        with p.open('xb') as f:f.write(data)
def uri(p):return 'project://'+p.relative_to(PROJECT).as_posix()
def local(uri,root=PROJECT):
    require(uri.startswith('project://Assets/'),'External asset')
    p=root/uri[10:]
    require(p.resolve().is_relative_to(root.resolve()),'Path outside project')
    return p
def asset_id(text):return digest(('day-2b/'+text).encode())[:16]
def entity(name,transform,**keys):
    return dict(id=asset_id('entity/'+name),name=name,parent=None,transform=transform,**keys)
def transform(a):
    a=np.array(a,dtype=np.float64)
    rot=a[:3,:3]
    scale=np.linalg.norm(rot,axis=0)
    if np.linalg.det(rot)<0:scale[0]*=-1
    q=Rotation.from_matrix(rot/scale)
    require(abs(q.as_matrix()*scale-rot).max()<2.e-5,'Non-TRS transform')
    return dict(position=a[:3,3].tolist(),rotationXYZW=q.as_quat().tolist(),scale=scale.tolist())
def revision(data):
    h=14695981039346656037
    for v in data:h=((h^v)*1099511628211)&0xffffffffffffffff
    return f'{h:016x}'

recipe=inputs(REF/'jobs/scene-day-final/recipe.json')
inspect=inputs(REF/'jobs/inspect-final/native-day-scene.json')
day=inputs(SOURCE/'day.json')
materials=inputs(BRIDGE/'sites01/bindings.json')['day']
show=inputs(SHOW/'Assets/Scenes/Showcase/Sponza.gescene')
channels=inputs(REF/'scalar/channels.json')
counts=collections.Counter()
links={}
def reuse(f,p):
    require(p.is_relative_to(PROJECT) and f.is_file() and f.resolve()==f.absolute(),'Unexpected source path '+str(f))
    p.parent.mkdir(parents=True,exist_ok=True)
    if not p.exists():os.link(f,p)
    require(p.samefile(f),'Shared file identity')
    links[uri(p)]=dict(path=f.as_posix(),size=f.stat().st_size,sha256=sha(f))
    return p

def make_materials():
    texture_assets={}
    material_assets={}
    def texture(path,role):
        path=Path(path)
        if not path.is_absolute():path=ROOT/path
        installed=SHOW/'Assets/Textures/Intel Sponza/Source'/path.name
        if installed.is_file():
            require(sha(installed)==sha(path),'Installed source mismatch')
            path=installed
        if path not in texture_assets:
            d=PROJECT/'Assets/Textures'
            target=reuse(path,d/'Source'/path.name)
            record=d/(path.stem+'.getexture')
            tid=asset_id('texture/'+path.name)
            put(record,dict(format='GEngineTexture',version=1,id=tid,name=path.stem,source=uri(target),
                    colorSpace='SRGB' if role=='BaseColor' else 'Linear',role=role,orientation='TopLeft',mips='Generate'))
            with Image.open(path) as im:
                counts['texels_'+role]+=im.width*im.height
                counts['maps_'+role]+=1
            texture_assets[path]=dict(id=tid,uri=uri(record))
        return texture_assets[path]
    for k,m in materials.items():
        bindings={}
        if m.get('color'):bindings['BaseColor']=dict(texture(m['color'],'BaseColor'),channel='RGBA')
        if m.get('normalMap'):bindings['Normal']=dict(texture(m['normalMap'],'Normal'),channel='RGB')
        if m.get('scalar'):
            if k in channels:
                row=channels[k]
                path=Path(row['source'])
                require(row['index']==m['channel'] and sha(path)==row['sourceHash'] and
                        sha(ROOT/m['scalar'])==row['sheetHash'],'Packed scalar mismatch')
                with Image.open(path) as im:
                    require(digest(im.getchannel('G').tobytes())==row['greenHash'],'G mismatch')
            else:
                require(m['channel']==1 and m['metal']>0,'Need original G+B channels')
                path=Path(m['scalar'])
            scalar=texture(path,'PackedORM')
            bindings['Roughness']=dict(scalar,channel='G')
            # Preserve both original lanes. Zero metallic factor on masonry,
            # even when the unused B channel carries nonzero source data.
            bindings['Metallic']=dict(scalar,channel='B')
        scale,bias,floor=m.get('curve',(m['rough'],0,0))
        f0=((m['ior']-1)/(m['ior']+1))**2
        name=k.replace(' | ',' - ')
        record=PROJECT/'Assets/Materials'/(name+'.gematerial')
        mid=asset_id('material/'+k)
        response=dict(colorGain=m['gain'],colorCeiling=m['limit'],roughnessBias=bias,roughnessFloor=floor,
                      sheen=m['sheen'],sheenRoughness=m['sheenRoughness'],diffuseTransmission=m['thin'])
        put(record,dict(format='GEngineMaterial',version=1,id=mid,name=name,
            kind='Transparent' if m['alpha']<1 else 'Standard',doubleSided=m['two'],
            normalBasis='MeshTangents' if m.get('normalMap') else 'UVDerivatives',
            normalConvention=m.get('convention','PositiveY'),normalStrength=m['normal'],
            metallic=m['metal'],roughness=scale,baseColor=[*m.get('base',[1,1,1]),m['alpha']],
            emissive=m['emission'],dielectricReflectance=[f0]*3,surfaceResponse=response,bindings=bindings))
        material_assets[k]=dict(id=mid,uri=uri(record))
    return material_assets

# The bridge wrote the shared vertex/index binaries in dictionary order.
# Resolve byte ranges by the checked primitive digest, never by Day order.
stream={p['sha256']:p for p in inputs(SOURCE/'night.json')['primitives']}
vb=np.memmap(SOURCE/'vertices.bin','<f4','r').reshape(-1,12)
ib=np.memmap(SOURCE/'indices.bin','<u4','r').reshape(-1,3)
bb=np.memmap(SOURCE/'bitangents.bin','<f4','r').reshape(-1,3)
def unpack(data,buf,i,offset=0):
    a=data['accessors'][i]
    view=data['bufferViews'][a['bufferView']]
    dtype=np.dtype({5126:'<f4',5125:'<u4',5123:'<u2',5121:'u1'}[a['componentType']])
    width={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
    return np.ndarray((a['count'],width),dtype,buf,
            offset=offset+view.get('byteOffset',0)+a.get('byteOffset',0),
            strides=(view.get('byteStride',width*dtype.itemsize),dtype.itemsize))

class Package:
    def __init__(self,name,material_assets):
        self.name=name
        self.folder=PROJECT/'Assets/Models'/name
        self.src=self.folder/'Source'
        self.material_assets=material_assets
        self.data=bytearray()
        self.views=[]
        self.access=[]
        self.ranges=[]
        self.bindings=[]
        self.parts=[]
        self.first=0
        self.shared=None
    def add(self,a,position=False):
        a=np.ascontiguousarray(a)
        width=a.shape[1]
        v=dict(buffer=0,byteOffset=len(self.data),byteLength=a.nbytes)
        self.data.extend(a.tobytes())
        self.data.extend(bytes((-len(self.data))%4))
        row=dict(bufferView=len(self.views),componentType={'f':5126,'I':5125,'L':5125,'H':5123}[a.dtype.char],
                 count=len(a),type=['','SCALAR','VEC2','VEC3','VEC4'][width])
        if position:row.update(min=a.min(axis=0).tolist(),max=a.max(axis=0).tolist())
        self.access.append(row)
        self.views.append(v)
        return len(self.access)-1
    def reference(self,original,i,base):
        a=deepcopy(original['accessors'][i])
        v=deepcopy(original['bufferViews'][a['bufferView']])
        v['buffer']=1
        v['byteOffset']=v.get('byteOffset',0)+base
        a['bufferView']=len(self.views)
        self.views.append(v)
        self.access.append(a)
        return len(self.access)-1
    def part(self,d,gltf=None,source=None,part=None,base=0):
        day_part=day['primitives'][d['primitive']]
        p=stream[day_part['sha256']]
        require((p['vertices'],p['faces'])==(day_part['vertices'],day_part['faces']),'Stream digest')
        begin=p['vertex'];end=begin+p['vertices']
        tri=ib[p['index']:p['index']+p['faces']].ravel()
        a=vb[begin:end]
        b=bb[begin:end]
        require(len(tri)==3*d['count'] and int(tri.max())<len(a),'Bad triangle')
        attrs={}
        if p['signed']:
            key=part['attributes']
            arrays={k:unpack(gltf,source,key[k],base) for k in ['POSITION','NORMAL','TANGENT','TEXCOORD_0']}
            pos,norm,tan,uv=arrays.values()
            ids=unpack(gltf,source,part['indices'],base).ravel()
            require(len(ids)==len(tri) and np.all(abs(tan[:,3])==1),'Donor frame')
            mapping=np.full(len(a),-1,dtype=np.int32)
            mapping[tri]=ids
            unused=np.flatnonzero(mapping<0)
            require(np.array_equal(unused,np.flatnonzero(np.bincount(ids,minlength=len(pos))==0)) and
                    np.array_equal(pos[unused],a[unused,:3]),'Unused source vertices')
            counts['unused_retained']+=len(unused)
            mapping[unused]=unused
            witness=np.cross(norm,tan[:,:3])*tan[:,3:]
            for original,frozen in ((pos,a[:,:3]),(tan[:,:3],a[:,8:11]),(uv,a[:,6:8]),(witness,b)):
                require(np.array_equal(original[ids],frozen[tri]),'Split corner mismatch '+d['name'])
            delta=np.linalg.norm(norm[mapping]-a[:,3:6],axis=1)
            counts['corner_normal_delta_gt_001']+=int((delta[tri]>.01).sum())
            counts['corner_invalid_frame']+=int((a[tri,11]==0).sum())
            counts['corner_reversed_sign']+=int(((a[tri,11]!=0)&(a[tri,11]!=tan[ids,3])).sum())
            counts['checked_signed_corners']+=len(ids)
            reverse=np.full(len(pos),-1,dtype=np.int32)
            reverse[ids]=tri
            reverse[unused]=unused
            shared=base!=0 and reverse.min()>=0 and np.array_equal(a[reverse[ids],3:6],a[tri,3:6])
            if shared:
                for attr in ('POSITION','TANGENT','TEXCOORD_0'):
                    attrs[attr]=self.reference(gltf,key[attr],base)
                idx=self.reference(gltf,part['indices'],base)
                attrs['NORMAL']=self.add(a[reverse,3:6])
                attrs['_GE_BITANGENT']=self.add(b[reverse])
                counts['shared_primitives']+=1
            else:
                attrs['POSITION']=self.add(a[:,:3],True)
                attrs['TEXCOORD_0']=self.add(a[:,6:8])
                attrs['NORMAL']=self.add(a[:,3:6])
                attrs['TANGENT']=self.add(tan[mapping])
                attrs['_GE_BITANGENT']=self.add(b)
                idx=self.add(tri.reshape(-1,1))
                counts['split_or_donor_primitives']+=1
        else:
            require(d['part']=='backing','Missing frame')
            attrs['POSITION']=self.add(a[:,:3],True)
            attrs['NORMAL']=self.add(a[:,3:6])
            idx=self.add(tri.reshape(-1,1))
        self.parts.append(dict(attributes=attrs,indices=idx,material=0,mode=4))
        self.ranges.append(dict(firstIndex=self.first,indexCount=len(tri),slot=0))
        self.bindings.append(dict(node=0,mesh=0,primitive=len(self.bindings),**self.material_assets[d['material']]))
        self.first+=len(tri)
    def save(self,label,original=None,original_source=None):
        buffers=[dict(uri='frames.bin',byteLength=len(self.data))]
        put(self.src/'frames.bin',self.data)
        sources=[dict(path='frames.bin',revision=revision(self.data),bytes=len(self.data))]
        if any(v['buffer']==1 for v in self.views):
            shared=reuse(original,self.src/'original.bin')
            require(original_source['bytes']==shared.stat().st_size,'GLB byte count')
            sources.append(dict(original_source,path='original.bin'))
            buffers.append(dict(uri='original.bin',byteLength=shared.stat().st_size))
        primary=self.name+'.gltf'
        node=label.replace(' | ',' - ')
        g=packed(dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],
                    nodes=[dict(name=node,mesh=0)],meshes=[dict(name=node,primitives=self.parts)],
                    materials=[dict(name='Source surface',pbrMetallicRoughness=dict(metallicFactor=0,roughnessFactor=1))],
                    accessors=self.access,bufferViews=self.views,buffers=buffers))
        put(self.src/primary,g)
        sources.insert(0,dict(path=primary,bytes=len(g),revision=revision(g)))
        refId=asset_id('default/'+self.name)
        default=self.folder/'Materials'/(refId+'.gematerial')
        put(default,dict(format='GEngineMaterial',version=1,id=refId,name='Source surface',kind='Standard'))
        record=self.folder/(self.name+'.gemodel')
        mid=asset_id('model/'+self.name)
        put(record,dict(format='GEngineModel',version=1,id=mid,name=self.name,displayName=node,
                        decoder='cgltf-1.15/glTF-2.0',primary=primary,sources=sources,images=[],textureAssets=[],
                        materials=[dict(name='Source surface',id=refId,uri=uri(default))],
                        nodes=[dict(name=node,parent=None,localMatrix=np.eye(4,dtype=int).ravel().tolist(),meshes=[0])],
                        meshes=[dict(name=node,primitives=self.ranges)],defaultBindings=self.bindings))
        counts['unique_models']+=1
        counts['auxiliary_model_bytes']+=len(self.data)+len(g)
        return dict(id=mid,uri=uri(record))

def models(material_assets):
    draws=day['draws']
    instances=[];slots=[];cache={}
    cursor=0
    def add(name,group,ref):
        e=entity(name,transform(group[0]['matrix']),modelInstance=dict(model=ref,nodeEdits=[],overrides=[]))
        instances.append(e)
        for i,d in enumerate(group):
            require(np.allclose(group[0]['matrix'],d['matrix'],atol=1.e-6,rtol=0),'Split placement')
            slots.append(dict(owner=e['id'],node=0,mesh=0,primitive=i,first=d['first'],count=d['count'],material=d['material']))
    for e in show['entities']:
        if 'modelInstance' not in e or e['name']=='master_material':continue
        path=local(e['modelInstance']['model']['uri'],SHOW)
        m=inputs(path)
        f=path.parent/'Source'/m['primary']
        group=draws[cursor:cursor+len(m['defaultBindings'])]
        cursor+=len(group)
        require(all(d['name'].startswith(e['name']) and d['part']=='base' and
                inputs(local(binding['uri'],SHOW))['name']==d['material']
                for d,binding in zip(group,m['defaultBindings'],strict=True)),'Base inventory')
        if path not in cache:
            buf=f.read_bytes()
            n=struct.unpack_from('<I',buf,12)[0]
            g=json.loads(buf[20:20+n])
            require(buf[24+n:28+n]==b'BIN\0','Expected embedded buffer')
            pkg=Package(m['name'],material_assets)
            for d,part in zip(group,g['meshes'][0]['primitives'],strict=True):
                pkg.part(d,g,buf,part,n+28)
            ref=pkg.save(e['name'],f,m['sources'][0])
            cache[path]=(ref,group)
        else:
            ref,original=cache[path]
            require(all(d['primitive']==o['primitive'] and d['material']==o['material']
                        for d,o in zip(group,original,strict=True)),'Instance drift')
        add(e['name'],group,ref)
    require(cursor==377,'Base count')
    donor=REF/'sources/intel'
    g=inputs(donor/'local.gltf')
    buf=(donor/g['buffers'][0]['uri']).read_bytes()
    for node in g['nodes']:
        if node['name'] in recipe['exclude']:continue
        parts=g['meshes'][node['mesh']]['primitives']
        group=draws[cursor:cursor+len(parts)]
        cursor+=len(parts)
        pkg=Package('Woven-'+node['name'],material_assets)
        for d,part in zip(group,parts,strict=True):
            require(d['name'].startswith(node['name']) and d['part']=='curtain','Curtain slot')
            pkg.part(d,g,buf,part)
        add(node['name'],group,pkg.save(node['name']))
    require(cursor==414 and draws[cursor]['part']=='backing','Curtain count')
    pkg=Package('Oak-backing',material_assets)
    pkg.part(draws[cursor])
    add('Gate - recessed oak backing',[draws[cursor]],pkg.save('Recessed oak backing'))
    return instances,slots

def sky():
    # A unit-white constant map with RGBE source calibration preserves
    # the exact scene-linear chromaticity prior to the FP16 cube upload.
    h=256;w=2*h
    color=recipe['sky']
    field=' '.join(map(str,color))
    row=bytes([2,2,w//256,w%256])
    for v in [128,128,128,129]:
        row+=bytes([255,v])*(w//127)+bytes([128+w%127,v])
    data=f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nGENGINE_LINEAR_GAIN={field}\n\n-Y {h} +X {w}\n'.encode()+row*h
    dst=PROJECT/'Assets/Environments'
    p=dst/'Source/OpenSky.hdr'
    put(p,data)
    # Same WIC card and display function as WritePanoramaCard.
    def channel(c):
        x=c/(1+c)
        return int(.5+255*(12.92*x if x<=.0031308 else 1.055*x**(1/2.4)-.055))
    bmp=bytes(map(channel,reversed(color)))*(384*192)
    header=struct.pack('<2sI4xIIiiHHII16x',b'BM',54+len(bmp),54,40,384,192,1,24,0,len(bmp))
    put(dst/('Preview-'+digest(data)+'.bmp'),header+bmp)
    asset=dst/'OpenSky.geenvironment'
    sid=asset_id('sky')
    put(asset,dict(format='GEngineEnvironment',version=1,id=sid,name='Uniform daylight',type='RadiancePanorama',
                  colorSpace='Linear',orientation='YUpLatLong',source=uri(p),originalName=p.name,revision=digest(data),
                  sourceWidth=w,sourceHeight=h,faceSize=128,irradianceSize=64,specularSize=128,brdfSize=512,
                  panoramaPreviewWidth=w,qualityPreset='Custom'))
    return entity('Uniform daylight',transform(np.eye(4)),environment=dict(id=sid,uri=uri(asset)),
                  visibility=dict(enabled=True,layers=4294967295)),recipe['dome']

def setup():
    source=next(e for e in show['entities'] if e['name']=='Daylight sun')
    l=deepcopy(source['light'])
    l.update(color=recipe['beamColor'],intensity=recipe['beam'])
    l['shadow']['sourceAngleDegrees']=recipe['diameter']
    z=np.array(recipe['toward'],dtype=np.float64)
    z/=np.linalg.norm(z)
    x=np.cross([0,1,0],z)
    x/=np.linalg.norm(x)
    y=np.cross(z,x)
    sun=entity('Daylight sun',transform(np.column_stack((x,y,z,24*z))),light=l)
    dome,scale=sky()
    entities=[sun,dome]
    for name,v in inspect['cameras'].items():
        a,b=v['clips']
        require(v['projection'][0][2]==0,'Unsupported horizontal shift')
        cam=dict(projection='Perspective',primary=name==recipe['primary'],nearPlane=a,farPlane=b,
                 verticalFovDegrees=v['vfov'],shiftY=v['projection'][1][2]*.5,visibleLayers=4294967295,
                 exposureEV=recipe['ev'],toneMapping='AgX')
        entities.append(entity(name,transform(v['matrix']),camera=cam))
    view=deepcopy(show['view'])
    for k in ['localLightingProbe','directionalLightmap','lightingQuality','lightingSha256','reflectionVisibility']:
        del view[k]
    view.update(skyIntensity=scale,iblIntensity=scale,skyRotationDegrees=0,exposureEV=[recipe['ev']]*4)
    return entities,view

def main(out):
    require(shutil.disk_usage(ROOT).free>40<<30,'Free-space guard')
    require(not SCENE.exists(),'Project already installed')
    os.chdir(ROOT)
    mats=make_materials()
    print('Native texture and material records',counts,flush=True)
    instances,slots=models(mats)
    entities,view=setup()
    scene=dict(show,entities=instances+entities,sceneId=asset_id('scene'),view=view)
    require(len(set(e['id'] for e in scene['entities']))==len(scene['entities']),'Entity IDs')
    project=inputs(next(SHOW.glob('*.geproject')))
    project.update(name=NAME,projectId=asset_id('project'),startupScene=uri(SCENE))
    profile=inputs(next(SHOW.glob('*.geproject.editor.json')))
    profile.update(startupFolder='project://Assets/Scenes',projectId=project['projectId'],startupScene=uri(SCENE),startupSandbox=False)
    put(out/'slots.json',slots)
    put(out/'links.json',links)
    put(out/'unlit-input.gescene',scene)
    put(SCENE,scene)
    put(PROJECT_FILE,project)
    put(PROJECT_FILE.with_suffix('.geproject.editor.json'),profile)
    counts.update(instances=len(instances),draws=len(slots),triangles=sum(d['count'] for d in slots),
                  reused_files=len(links),reused_bytes=sum(x['size'] for x in links.values()))
    put(out/'inventory.json',dict(counts=counts,recipe=recipe,scene=sha(SCENE),project=sha(PROJECT_FILE)))
    print(counts)
if __name__=='__main__':main(Path(sys.argv[1]))
