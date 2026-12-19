from paths import *
import zipfile,io,types
from collections import Counter
import numpy as np
from PIL import Image
def parse():
    z=zipfile.ZipFile(archive)
    pkg=types.ModuleType('fbx')
    pkg.__path__=[str(blender/'4.5/scripts/addons_core/io_scene_fbx')]
    sys.modules['fbx']=pkg
    from fbx import parse_fbx
    import contextlib
    parse_fbx.open=lambda *_:contextlib.closing(io.BytesIO(z.read('Bistro_v5_2/BistroExterior.fbx')))
    tree,version=parse_fbx.parse(None)
    objects,connections=([a for a in tree.elems if a.id==tag][0].elems for tag in (b'Objects',b'Connections'))
    return version,objects,connections

def survey(out):
    version,objects,connections=parse()
    def decode(a):return a.split(b'\0')[0].decode(errors='replace') if isinstance(a,bytes) else a
    def props(o):return {decode(p.props[0]):list(map(decode,p.props[4:])) for sub in o.elems if sub.id==b'Properties70' for p in sub.elems if p.id==b'P'}
    mats,attrs,tex={},{},{}
    for o in objects:
        if o.id==b'Material':
            mats[o.props[0]]=dict(name=decode(o.props[1]),properties=props(o),textures={})
        if o.id==b'NodeAttribute' and o.props[-1] in (b'Camera',b'Light'):
            attrs[o.props[0]]=dict(name=decode(o.props[1]),kind=decode(o.props[-1]),properties=props(o))
        if o.id==b'Texture':
            tex[o.props[0]]=next((decode(e.props[0]).replace('\\','/').split('/')[-1] for e in o.elems if e.id==b'RelativeFilename'),'?')
    for c in connections:
        t,a,b,*attr=c.props
        if a in tex and b in mats:mats[b]['textures'][decode(attr[0])]=tex[a]
    print('archive',version,len(mats),Counter(a['kind'] for a in attrs.values()))
    for m in mats.values():
        p=m['properties']
        if any(p.get('EmissiveColor',[])) or any('emiss' in x.lower() for x in m['textures']):
            print(m['name'],p.get('EmissiveColor'),p.get('EmissiveFactor'),p.get('Emissive'),{k:v for k,v in m['textures'].items() if 'emiss' in k.lower()})
    write(out/'fbx.json',dict(version=version,materials=list(mats.values()),attributes=list(attrs.values())))
    refs=Counter(s['material']['uri'] for e in read(day)['entities'] for s in e.get('modelInstance',{}).get('overrides',[]))
    data={}
    for uri in sorted(refs):
        m=read(assets/uri[10:])
        row=data[uri]=dict(count=refs[uri],factor=m['emissive'])
        if 'Emissive' in m['bindings']:
            t=read(assets/m['bindings']['Emissive']['uri'][10:])
            a=np.array(Image.open(assets/t['source'][10:]).convert('RGB'))
            row.update(min=a.min((0,1)),max=a.max((0,1)),mean=a.mean((0,1)),tex=t)
            print(refs[uri],m['name'],m['emissive'],row['min'],row['max'],row['mean'].round(1))
    write(out/'current.json',data)
if __name__=='__main__':survey(scratch(sys.argv[1]))
