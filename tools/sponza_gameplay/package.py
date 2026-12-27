"""Write an isolated Showcase asset set. The project receives no files here."""
from copy import deepcopy
from scipy.spatial.transform import Rotation
from capture import *

MAT=Path('Assets/Materials')/NAME
MODEL=Path('Assets/Models')/NAME
ENV=Path('Assets/Environments')/NAME
DEPTH=Path('Assets/Reflection Visibility')/(NAME+'.gerv')
PROBES=Path('Assets/Irradiance Fields')/(NAME+'.geirr')

def uid(name):
    return digest(('sponza-gameplay-g1/'+name).encode())[:16]

def uri(p):
    return 'project://'+p.as_posix()

def revision(data):
    h=14695981039346656037
    for v in data:h=((h^v)*1099511628211)&0xffffffffffffffff
    return f'{h:016x}'

def transform(m):
    a=np.array(m)
    lengths=np.linalg.norm(a[:3,:3],axis=0)
    r=Rotation.from_matrix(a[:3,:3]/lengths)
    check(abs(r.as_matrix()*lengths-a[:3,:3]).max()<.00001,'TRS')
    return dict(position=a[:3,3].tolist(),rotationXYZW=r.as_quat().tolist(),scale=lengths.tolist())

def entity(name,trs,**parts):
    return dict(id=uid('entity/'+name),name=name,parent=None,transform=trs,**parts)

class Package:
    def __init__(self,out):
        self.out=out
        self.materials={}
        self.finishes={}
        self.shared={}
        self.docs={}
        self.assets={}

    def asset(self,path,doc):
        check(path not in self.docs and doc['id'] not in self.assets,path)
        self.docs[path]=doc
        self.assets[doc['id']]=path
        put(self.out/path,doc)
        return dict(id=doc['id'],uri=uri(path))

    def lookup(self,ref):
        path=Path(ref['uri'][10:])
        check(ref['uri']==uri(path) and path.parts[0]=='Assets' and '..' not in path.parts,ref)
        if path in self.docs:doc=self.docs[path]
        else:
            p=SHOW/path
            check(p.resolve().is_relative_to(SHOW),'Asset outside project')
            if path.as_posix() not in self.shared:self.shared[path.as_posix()]=sha(p)
            doc=read(p)
        check(doc['id']==ref['id'],path)
        return doc

    def night_surface(self,ref):
        if ref['id'] in self.materials:return self.materials[ref['id']]
        d=deepcopy(self.lookup(ref))
        name=d['name']
        source=bindings()[name.replace(' - ',' | ')]
        for binding in d['bindings'].values():self.lookup(binding)
        scale,bias,floor=source.get('curve',(source['rough'],0,0))
        d['id']=uid('material/'+name)
        d['roughness']=scale
        d['surfaceResponse'].update(colorGain=source['gain'],colorCeiling=source['limit'],roughnessBias=bias,
              roughnessFloor=floor,sheen=source['sheen'],sheenRoughness=source['sheenRoughness'],
              diffuseTransmission=source['thin'])
        check(d['emissive']==[0,0,0] and d['doubleSided']==source['two'] and d['normalStrength']==source['normal']
              and d['metallic']==source['metal'] and d['baseColor']==[*source.get('base',[1,1,1]),source['alpha']],name)
        surface=self.asset(MAT/(name+'.gematerial'),d)
        self.materials[ref['id']]=surface
        return surface

    def architecture(self,source):
        result=[]
        count=0
        for old in source['entities']:
            if 'modelInstance' not in old or old['name'].startswith(('lamp_','lamps_')):continue
            e=deepcopy(old)
            check(e['parent'] is None and not e['modelInstance']['overrides'],e['name'])
            e['id']=uid('entity/base/'+old['id'])
            m=e['modelInstance']
            doc=self.lookup(m['model'])
            for row in doc['defaultBindings']:
                m['overrides'].append(dict(node=row['node'],mesh=row['mesh'],primitive=row['primitive'],
                                  material=self.night_surface(row)))
                count+=1
            result.append(e)
        check(len(result)==108 and count==349 and len(self.materials)==30,'Geometry overrides')
        return result

    def finish(self,name,entry):
        color,metal,r=FINISH[name]
        le=[0.,0.,0.]
        if name==GLASS:
            le=entry['emission']
            name+=' '+str(entry['index']+1).zfill(2)
        if name not in self.finishes:
            doc=dict(format='GEngineMaterial',version=1,id=uid('lamp/'+name),name=name,kind='Standard',
                doubleSided=False,normalBasis='UVDerivatives',normalConvention='PositiveY',normalStrength=0.,
                metallic=metal,roughness=r,baseColor=[*color,1.],emissive=le,dielectricReflectance=[.04]*3,
                bindings={})
            self.finishes[name]=self.asset(MAT/(name+'.gematerial'),doc)
        return self.finishes[name]

    def fixture(self,entry):
        name='Lantern-'+str(entry['index']+1).zfill(2)
        title=entry['role'].capitalize()+' lantern '+name[-2:]
        folder=MODEL/name
        access,views,parts,slots,ranges=[],[],[],[],[]
        raw=bytearray()
        def array(a,position=False):
            v=dict(buffer=0,byteOffset=len(raw),byteLength=a.nbytes)
            views.append(v)
            raw.extend(a.tobytes())
            desc=dict(bufferView=len(views)-1,componentType=5126 if a.dtype.kind=='f' else 5125,
                      count=len(a),type='SCALAR' if a.ndim==1 else 'VEC3')
            if position:desc.update(min=a.min(axis=0).tolist(),max=a.max(axis=0).tolist())
            access.append(desc)
            return len(access)-1
        first=0
        for finish,tri in entry['geometry'].items():
            p=np.subtract(tri,entry['position']).astype('<f4')
            n=unit(np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]))
            check(np.linalg.norm(n,axis=-1).min()>.999,'Degenerate housing')
            vertices=p.reshape(-1,3)
            attributes=dict(POSITION=array(vertices,True),NORMAL=array(np.repeat(n,3,axis=0)))
            parts.append(dict(attributes=attributes,indices=array(np.arange(len(vertices),dtype='<u4')),material=0,mode=4))
            ranges.append(dict(firstIndex=first,indexCount=len(vertices),slot=0))
            first+=len(vertices)
            slots.append(dict(node=0,mesh=0,primitive=len(slots),**self.finish(finish,entry)))
        primary=name+'.gltf'
        data=dict(asset=dict(version='2.0'),scene=0,scenes=[dict(nodes=[0])],nodes=[dict(name=title,mesh=0)],
             meshes=[dict(name=title,primitives=parts)],materials=[dict(name='Source surface',
             pbrMetallicRoughness=dict(metallicFactor=0,roughnessFactor=1))],accessors=access,
             bufferViews=views,buffers=[dict(uri='fixture.bin',byteLength=len(raw))])
        sources=[]
        for fn,bytes_ in [(primary,json.dumps(data,separators=(',',':'),allow_nan=False).encode()),('fixture.bin',raw)]:
            put(self.out/folder/'Source'/fn,bytes_)
            sources.append(dict(path=fn,bytes=len(bytes_),revision=revision(bytes_)))
        default=uid('default/'+name)
        mat=self.asset(folder/'Materials'/(default+'.gematerial'),dict(format='GEngineMaterial',version=1,id=default,
                  name='Source surface',kind='Standard'))
        doc=dict(format='GEngineModel',version=1,id=uid('fixture/'+name),name=name,displayName=title,
             decoder='cgltf-1.15/glTF-2.0',primary=primary,sources=sources,images=[],textureAssets=[],
             materials=[dict(name='Source surface',**mat)],nodes=[dict(name=title,parent=None,
             localMatrix=np.eye(4,dtype=int).ravel().tolist(),meshes=[0])],
             meshes=[dict(name=title,primitives=ranges)],defaultBindings=slots)
        model=self.asset(folder/(name+'.gemodel'),doc)
        lantern=entity(title,TR(entry['position']),modelInstance=dict(model=model,nodeEdits=[],overrides=[]))
        light=entity('Point '+name[-2:],TR(),light=entry['light'])
        light['parent']=lantern['id']
        return lantern,light

    def environment(self,name,data,preview,w,edge):
        rev=digest(data)
        path=ENV/'Source'/(name+'.hdr')
        put(self.out/path,data)
        put(self.out/ENV/('Preview-'+rev+'.bmp'),preview)
        asset=self.asset(ENV/(name+'.geenvironment'),dict(format='GEngineEnvironment',version=1,
                 id=uid('environment/'+name),name=name,type='RadiancePanorama',colorSpace='Linear',
                 orientation='YUpLatLong',source=uri(path),originalName=path.name,revision=rev,sourceWidth=w,
                 sourceHeight=w//2,faceSize=edge,irradianceSize=64,specularSize=edge,brdfSize=512,
                 panoramaPreviewWidth=w,qualityPreset='Custom'))
        return asset,rev

    def sky(self,recipe):
        field=' '.join(map(str,recipe['sky']))
        w,h=512,256
        row=bytes([2,2,w//256,w%256])
        for v in [128,128,128,129]:
            row+=bytes([255,v])*(w//127)+bytes([128+w%127,v])
        data=f'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\nGENGINE_LINEAR_GAIN={field}\n\n-Y {h} +X {w}\n'.encode()+row*h
        preview=browser_card(np.array(recipe['sky'])[None,None,:])
        sky,_=self.environment('Night sky',data,preview,w,128)
        return entity('Midnight sky',TR(),environment=sky,visibility=dict(enabled=True,layers=4294967295))

    def scene(self,rig,depth,capture):
        source=read(DAY)
        recipe=setup()
        view=deepcopy(source['view'])
        for k in ['directionalLightmap','lightingSha256','lightingQuality','reflectionVisibility']:del view[k]
        view.update(iblIntensity=recipe['dome'],skyIntensity=recipe['dome'],exposureEV=[recipe['ev']]*4,
                    correlatedDirectSpecular=True,
                    msaaSamples=4,textureAnisotropy=16,textureDetail='Full',shadowQuality='High',shadowFilter='PerLight')
        c=read(capture/'capture.json')
        d=read(depth/'depth.json')
        check(c['key']==d['key'] and digest(json.dumps(rig).encode())==c['rig'],'Capture agreement')
        for prop,src,dest,key in [('reflectionVisibility',depth/'Night.gerv',DEPTH,d['sha256']),
                                  ('irradianceField',capture/'Preview.geirr',PROBES,c['field'])]:
            pin(src,key)
            put(self.out/dest,src.read_bytes())
            view[prop]=dict(uri=uri(dest),sha256=key)
        view['irradianceField'].update(enabled=True,showUnsupported=False)
        asset,rev=self.environment('Moon Court return',(capture/'Court.hdr').read_bytes(),
                                   (capture/'Court.bmp').read_bytes(),1024,256)
        check(rev==c['environment'],'Stale environment')
        view['localLightingProbe']=dict(environment=asset,captureRevision=rev,captureGain=1.,enabled=True,
                localSpecular=True,localDiffuse=False,boxProjection=True,origin=ORIGIN.tolist(),
                minimum=[-14.55,-1.1,-3.45],maximum=[14.15,13.,3.45],blendDistance=1.05)
        sky=self.sky(recipe)
        lamp=deepcopy(next(row['light'] for row in source['entities'] if 'light' in row))
        lamp.update(color=recipe['beamColor'],intensity=recipe['beam'])
        lamp['shadow']['sourceAngleDegrees']=recipe['diameter']
        moon=entity('Moon',transform(pose(24*unit(np.array(recipe['toward'])),[0.,0.,0.])),light=lamp)
        entities=[]
        cams=cameras()
        for name in ['Moon Court','Silk Arcade','Lion relief','Floor lanterns','Hanging lanterns','Grazing paving','Gate','PhysCamera003']:
            v=cams[name]
            check(v['projection'][0][2]==0,name)
            cam=dict(projection='Perspective',primary=name=='Moon Court',nearPlane=v['clips'][0],farPlane=v['clips'][1],
                     verticalFovDegrees=v['vfov'],shiftY=v['projection'][1][2]*.5,visibleLayers=4294967295,
                     exposureEV=recipe['ev'],toneMapping='AgX')
            entities.append(entity(name,transform(v['matrix']),camera=cam))
        entities.extend([moon,sky])
        for r in rig:entities.extend(self.fixture(r))
        entities.extend(self.architecture(source))
        check(len(set(e['id'] for e in entities))==len(entities)==176,'Scene inventory')
        doc=dict(format='GEngineScene',version=1,sceneId=uid('scene'),view=view,physics=source['physics'],
                 assemblies=[],entities=entities)
        put(self.out/SCENE,doc)
        manifest={p.relative_to(self.out).as_posix():sha(p) for p in sorted((self.out/'Assets').rglob('*')) if p.is_file()}
        check(set(manifest).isdisjoint(read(WORK/'baseline.json')['existing']),'Project collision')
        put(self.out/'manifest.json',dict(scene=SCENE,sceneId=uid('scene'),files=manifest,shared=self.shared,geometry=d['key'],
              sources={str(p):sha(p) for p in (DAY,HERE/'package.py',capture/'capture.json',depth/'depth.json')}))
        print(len(manifest),'files',len(self.assets),'assets',len(self.shared),'shared',len(entities),'entities',uid('scene'))

if __name__=='__main__':
    label,rig,depth,capture=sys.argv[1:]
    inputs()
    Package(fresh(label)).scene(read(WORK/rig/'fixtures.json')['configs']['C'],WORK/depth,WORK/capture)
