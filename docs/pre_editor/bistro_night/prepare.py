"""Recover fixture apertures from connected emissive geometry, never by entity name."""
from geometry import *
import struct
from PIL import Image
def write_input(out):
    assert mesh['sha']==sha(lab/'mesh/triangles.bin')
    cs=read(lab/'survey/emit.json')
    groups=[]
    # Coaxial skins of a lamp are one proposal. Both remain in the visibility structure.
    # The distribution below covers the union of their projected solid angles.
    for c in cs:
        other=next((k for k in groups if k['mat']==c['mat'] and np.linalg.norm(np.array(k['center'])-c['center'])<.003),None)
        if other:other['indices'].extend(c['indices'])
        else:groups.append(c)
    emit=np.full(mesh['count'],-1,np.int32)
    mat=np.zeros(mesh['count'],np.uint32)
    for r in mesh['rows']:mat[r['first']:r['first']+r['count']]=r['mat']
    proposals=[]
    for k,c in enumerate(groups):
        ids=c['indices']
        emit[ids]=k
        p=tri[ids,:,:3].astype(float)
        center=(p.max((0,1))+p.min((0,1)))*.5
        radius=np.linalg.norm(p-center,axis=-1).max()
        area=np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0])*.5
        h=area.sum(0)
        normal=h/max(1.e-20,np.linalg.norm(h))
        planar=np.linalg.norm(h)>.999*np.linalg.norm(area,axis=1).sum()
        proposals.append(dict(center=center,radius=radius*1.0001,mat=c['mat'],area=np.linalg.norm(area,axis=1).sum(),
                              normal=normal if planar else np.zeros(3),triangles=len(ids)))
    print('Emitters',len(groups),'planar',sum(np.linalg.norm(q['normal'])>.5 for q in proposals))
    write(out/'emitters.json',proposals)
    with (out/'objects.bin').open('xb') as f:
        f.write(struct.pack('<3I',len(mat),len(materials),len(groups)))
        mat.tofile(f)
        emit.tofile(f)
        for c in proposals:f.write(struct.pack('<7fI',*c['center'],c['radius'],*c['normal'],c['mat']))
    with (out/'textures.bin').open('xb') as f:
        for m in materials:
            assert m['kind'] in ('Masked','Standard') and m['doubleSided']==(m['kind']=='Masked')
            assert m['baseColor']==[1]*4 and m['roughness']==m['metallic']==1 and not m.get('uvTiling')
            f.write(struct.pack('<I3f',int(m['doubleSided']),*m['emissive']))
            for kind in ['BaseColor','Metallic','Emissive']:
                ref=m['bindings'].get(kind)
                if not ref:
                    f.write(struct.pack('<I',0))
                    continue
                tex=read(assets/ref['uri'][10:])
                assert tex['orientation']=='TopLeft'
                if kind=='Metallic':assert m['bindings']['Roughness']['uri']==ref['uri'] and ref['channel']=='B'
                path=str(assets/tex['source'][10:]).encode('ascii')
                f.write(struct.pack('<I',len(path))+path)
    print('textures',(out/'textures.bin').stat().st_size)
if __name__=='__main__':write_input(scratch(sys.argv[1],5))
