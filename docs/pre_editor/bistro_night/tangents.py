"""Application-independent audit of which texture direction the frame actually follows."""
from geometry import *
import struct
from collections import defaultdict
def attributes(uri):
    path=assets/uri[10:]
    raw=(path.parent/'Source'/read(path)['primary']).read_bytes()
    size=struct.unpack_from('<I',raw,12)[0]
    data=json.loads(raw[20:20+size])
    buf=memoryview(raw)[28+size:]
    def lookup(j):
        a=data['accessors'][j]
        view=data['bufferViews'][a['bufferView']]
        assert 'byteStride' not in view
        fmt={5126:'<f4',5123:'<u2',5125:'<u4'}[a['componentType']]
        n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4}[a['type']]
        return np.frombuffer(buf,fmt,a['count']*n,view.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,n)
    for row in data['meshes'][0]['primitives']:
        yield lookup(row['indices']).reshape(-1,3),{k:lookup(i) for k,i in row['attributes'].items()}
def audit(tag):
    out=scratch(tag)
    stats=defaultdict(list)
    entities={e['id']:e for e in layout()['entities']}
    def world(e):
        a=e['transform']
        t=Rotation.from_quat(a['rotationXYZW']).as_matrix()@np.diag(a['scale'])
        return t if e['parent'] is None else world(entities[e['parent']])@t
    unit=lambda q:q/np.maximum(np.linalg.norm(q,axis=-1,keepdims=True),1.e-18)
    total=0
    for e in entities.values():
        if 'modelInstance' not in e:continue
        m=e['modelInstance']
        xf=world(e)
        slots={r['key'][2]:names[r['mat']] for r in mesh['rows'] if e['id']==r['owner']}
        for j,(ix,att) in enumerate(attributes(m['model']['uri'])):
            total+=len(ix)
            if 'TANGENT' not in att:continue
            p=att['POSITION'][ix]@xf.T
            edge=p[:,1:]-p[:,:1]
            tex=att['TEXCOORD_0'][ix].astype(float)
            st=tex[:,1:]-tex[:,:1]
            valid=np.abs(np.linalg.det(st))>1.e-9
            if not valid.any():continue
            T=att['TANGENT'][ix[valid]]
            b=(np.cross(att['NORMAL'][ix[valid]],T[:,:,:3])*T[:,:,3:])@xf.T
            dv=np.linalg.solve(st[valid],edge[valid])[:,1:2]
            align=(unit(b)*unit(dv)).sum(-1)
            stats[slots[j]].append([len(ix),len(align),np.sum(align>0),float(align.sum()),float(np.median(align))])
    assert total==mesh['count']
    rows={}
    for k,a in stats.items():
        table=np.array(a)
        tris,n,pos,mean,_=table.sum(0)
        rows[k]=dict(triangles=int(tris),tested=int(n),positive=pos/(3*n),mean=mean/(3*n),medianOfMedians=np.median(table[:,4]))
        if names.index(k) in (7,8,10,19,30,31,32,63,65,69,76,83,85,94,110):
            print(k,int(n),*[round(float(v),4) for v in (pos/(3*n),mean/(3*n),np.median(table[:,4]))])
    write(out/'frame.json',rows)
if __name__=='__main__':audit(sys.argv[1])
