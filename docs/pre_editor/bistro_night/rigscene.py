"""Author two stationary suspensions using only v5.2 transforms and material references.
The measured framing constrains their pose once. Neither runtime nor transport uses a camera.
"""
from anchors import *
from PIL import Image
def clearance(tris,p):
    # Exact distance to the nearest triangle, including edges and vertices.
    dot=lambda a,b:np.sum(a*b,axis=-1)
    a,b,c=(v-p for v in tris.transpose(1,0,2))
    n=np.cross(b-a,c-a)
    value=np.full(len(a),np.inf)
    inside=np.ones(len(a),bool)
    for i,j in ((a,b),(b,c),(c,a)):
        d=j-i
        inside&=dot(np.cross(i,j),n)>=0
        t=np.clip(-dot(i,d)/np.maximum(dot(d,d),1.e-24),0,1)
        q=i+t[:,None]*d
        value=np.minimum(value,dot(q,q))
    nonzero=inside&(dot(n,n)>1.e-24)
    value[nonzero]=dot(n[nonzero],a[nonzero])**2/dot(n[nonzero],n[nonzero])
    return np.sqrt(value.min())
def prepare(out):
    assert not variant
    doc=layout()
    data=read(lab/'rig/rig.json')
    slots=read(lab/'fixturesA/comparison.json')
    survey=read(lab/'survey/emit.json')
    anchor=read(lab/'anchors/anchors.json')
    palette={}
    source=np.array(Image.open(target))
    for e in doc['entities']:
        if e['name'] in slots:
            for part in e['modelInstance']['overrides']:
                ref=part['material']
                key=Path(ref['uri']).stem
                if key.startswith('Paris_StringLights_01_'):palette[key.split('_')[3]]=ref
    changes={}
    checks={}
    for label,marks in targets.items():
        e=next(x for x in doc['entities'] if x['name']==label)
        parent=next(x for x in doc['entities'] if x['id']==e['parent'])['transform']
        assert parent==dict(position=[0,0,0],scale=[.016]*3,rotationXYZW=[0,0,0,1])
        f=e['transform']
        origin=np.array(f['position'])*.016
        pose=np.array(data[label]['diagnosticPose'])
        delta=R.from_rotvec(pose[3:])
        def moved(p):return origin+pose[:3]+delta.apply(np.asarray(p)-origin)
        adjusted=dict(f,position=(origin+pose[:3])/.016,rotationXYZW=(delta*R.from_quat(f['rotationXYZW'])).as_quat())
        # Wind 18 supplies the same red, green, red, pink, white arrangement
        # on this mesh. Keep every slot not identified in the reference.
        replace={5:'Red'} if label.endswith('22') else {2:'Red',3:'Green',4:'White',5:'Pink'}
        if label.endswith('21'):
            peer=next(x for x in doc['entities'] if x['name']=='StringLight_Wind_18')
            assert peer['modelInstance']['model']==e['modelInstance']['model']
            for s in peer['modelInstance']['overrides']:
                if s['primitive'] in replace:assert s['material']==palette[replace[s['primitive']]]
        changes[e['id']]=dict(name=label,model=e['modelInstance']['model'],transform=adjusted,
                              slots={k:palette[v] for k,v in replace.items()})
        tips=moved(data[label]['anchors'])
        assert np.allclose(tips,data[label]['diagnosticEnds'])
        supports=anchor[label]
        for old,new in zip(supports['current'],supports['diagnostic']):
            assert old[0]['m']==new[0]['m'] and new[0]['t']<0
        bulbs=[]
        for item in slots[label]['assignment']:
            for b in item['bulbs']:
                lamp=survey[b['id']]
                original=np.asarray(b['position'])
                radius=np.max(np.linalg.norm(tri[lamp['indices'],:,:3]-original,axis=-1))
                after=moved(original)
                bulbs.append(dict(id=b['id'],p=after,radius=radius))
        _,geo=near_candidates(np.r_[tips,[b['p'] for b in bulbs]])
        for b in bulbs:
            q=b['p']
            subset=geo[((geo.max(1)>q-1)&(geo.min(1)<q+1)).all(1)]
            b['clearance']=min(1.,clearance(subset,q) if len(subset) else 1.)
            assert b['radius']<b['clearance'],b
            if b['id'] in marks:
                x,y=marks[b['id']]
                b['target']=dict(pixel=[x,y],rgb=source[y,x,:3])
        checks[label]=dict(bulbs=bulbs,supports=supports,pose=pose,positionResidual=data[label]['diagnosticDelta'])
        print(label,'minimum bulb clearance',min(b['clearance']-b['radius'] for b in bulbs))
    write(out/'layout.json',dict(source=sha(day),reference=sha(target),changes=changes))
    write(out/'physical.json',checks)
if __name__=='__main__':prepare(scratch(sys.argv[1],5))
