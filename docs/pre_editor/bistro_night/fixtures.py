"""Cross-check each hanging bulb against FBX geometry, assignment and animation connections."""
from geometry import *
from source import parse
from collections import defaultdict
def name(o):return o.props[1].split(b'\0')[0].decode('utf8',errors='replace')
def get(o,key):return next(x for x in o.elems if x.id==key)
def verify(tag):
    out=scratch(tag)
    version,objects,connections=parse()
    ob={o.props[0]:o for o in objects}
    link=defaultdict(list)
    for c in connections:
        if c.props[1] in ob:link[c.props[2]].append((ob[c.props[1]],c.props[3:]))
    def props(o):
        return {x.props[0].decode():x.props[4:] for x in get(o,b'Properties70').elems if x.id==b'P'}
    active=read(day)['entities']
    fixtures=read(lab/'survey/emit.json')
    result={}
    allstr=[]
    for a in active:
        if not a['name'].startswith('StringLight_'):continue
        o=next(o for o in objects if o.id==b'Model' and name(o)==a['name'])
        model=o.props[0]
        geom=next(x for x,k in link[model] if x.id==b'Geometry')
        attributes=props(o)
        src=[name(x) for x,k in link[model] if x.id==b'Material']
        v=np.array(get(geom,b'Vertices').props[0]).reshape(-1,3)
        indices=np.array(get(geom,b'PolygonVertexIndex').props[0]).reshape(-1,3)
        assert np.all(indices[:,2]<0)
        indices[:,2]=-indices[:,2]-1
        mats=np.array(get(get(geom,b'LayerElementMaterial'),b'Materials').props[0])
        assert len(mats)==len(indices)
        f=a['transform']
        assert np.allclose(attributes['Lcl Translation'],f['position'])
        def point(t):
            return (np.array(t)*f['scale'])@Rotation.from_quat(f['rotationXYZW']).as_matrix().T+f['position']
        srcPos=point(v)[indices]
        if a['parent']:
            u=next(e for e in active if e['id']==a['parent'])['transform']
            srcPos=(srcPos*u['scale'])@Rotation.from_quat(u['rotationXYZW']).as_matrix().T+u['position']
        animation={}
        for node,key in link[model]:
            if node.id!=b'AnimationCurveNode':continue
            for c,channel in link[node.props[0]]:
                if c.id!=b'AnimationCurve':continue
                time=np.array(get(c,b'KeyTime').props[0])/46186158000
                values=np.array(get(c,b'KeyValueFloat').props[0])
                k=' '.join(v.decode() for v in key+channel)
                animation[k]=dict(keys=len(time),range=[float(min(values)),float(max(values))],first=float(values[0]),start=time[0],end=time[-1])
        draws=[r for r in mesh['rows'] if r['owner']==a['id']]
        record=[]
        for r in draws:
            ids=range(r['first'],r['first']+r['count'])
            xyz=tri[ids,:,:3].reshape(-1,3)
            same=[]
            for key,n in enumerate(src):
                candidate=srcPos[mats==key].reshape(-1,3)
                if len(candidate)==len(xyz):
                    d=np.linalg.norm(np.r_[np.amin(candidate,0)-np.amin(xyz,0),np.amax(candidate,0)-np.amax(xyz,0)])
                    same.append((d,n))
            distance,slot=min(same)
            bulbs=[dict(id=i,position=c['center']) for i,c in enumerate(fixtures) if c['indices'][0] in ids]
            record.append(dict(reference=slot,assignment=names[r['mat']],delta=distance,bulbs=bulbs))
            allstr.append(record[-1])
        print(a['name'],len(animation),len(record),max(x['delta'] for x in record),sum(x['reference']==x['assignment'] for x in record),[(x['assignment'][22:26],[v['id'] for v in x['bulbs']]) for x in record if x['bulbs']])
        result[a['name']]=dict(assignment=record,animation=animation,source=src)
    write(out/'comparison.json',result)
    print('slots',len(allstr),'max position delta',max(x['delta'] for x in allstr))
if __name__=='__main__':verify(sys.argv[1])
