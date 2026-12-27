"""Bistro material and first-hit survey against the retained rigged exterior."""
from trace import World
from gameplay import *
from PIL import Image
from collections import defaultdict

def survey(out):
    m=read(BISTRO/'mesh/mesh.json')
    source=BISTRO/'mesh/triangles.bin'
    pin(source,m['sha'])
    xyz=np.memmap(source,'<f4','r').reshape(m['count'],3,8)[:,:,:3]
    obj=np.memmap(BISTRO/'inputs/objects.bin','<i4','r')
    n,nm,k=obj[:3]
    check((n,nm,k)==(len(xyz),len(m['mats']),132),'Bistro rig')
    materials,regions=obj[3:3+n],obj[3+n:3+2*n]
    proposal=read(BISTRO/'inputs/emitters.json')
    groups=defaultdict(list)
    for component in read(BISTRO/'survey/emit.json'):
        ids=np.unique(regions[component['indices']])
        check(len(ids)==1 and ids[0]>=0,'Disconnected ownership')
        groups[int(ids[0])].append(len(component['indices']))
    check(len(groups)==132 and sum(map(len,groups.values()))==160,'Component closure')
    scene=read(SHOW/'Assets/Scenes/Showcase/Bistro Night.gescene')
    entities={e['id']:e for e in scene['entities']}
    paths={}
    def asset(uri):
        f=SHOW/uri[10:]
        h=sha(f)
        if uri[10:] in m['inputs']:check(h==m['inputs'][uri[10:]],f)
        paths[uri]=h
        return read(f)
    mats={}
    for j in sorted(set(p['mat'] for p in proposal)):
        mat=asset(m['mats'][j])
        tex=asset(mat['bindings']['Emissive']['uri'])
        im=SHOW/tex['source'][10:]
        paths[tex['source']]=sha(im)
        with Image.open(im) as image:
            rgb=image.convert('RGB')
            extrema=rgb.getextrema()
            avg=(np.array(rgb.resize((1,1))).ravel()).tolist()
        mats[j]=dict(material=m['mats'][j],source=tex['source'],kind=mat['kind'],two=mat['doubleSided'],
                     scale=mat['emissive'],rgb8Range=extrema,average8=avg)
    order=np.argsort(regions)
    spans=np.searchsorted(regions[order],np.arange(k+1))
    offsets=[r['first'] for r in m['rows']]
    hits=[]
    view=sphere(256)
    band=[view[:,1]<-.5,abs(view[:,1])<=.5,view[:,1]>.5]
    with World(xyz) as world:
        for i,p in enumerate(proposal):
            ids=order[spans[i]:spans[i+1]]
            points=xyz[ids]
            center=np.array(p['center'])
            check(np.all(materials[ids]==p['mat']) and len(ids)==p['triangles'],'Emissive faces')
            row=m['rows'][np.searchsorted(offsets,min(ids),side='right')-1]
            owner=entities[row['owner']]
            model=owner['modelInstance']['model']
            if model['uri'] not in paths: asset(model['uri'])
            # Each direction tests the centre and four off-axis hits on a disk
            # (a near-field shape/obstruction witness, not a solid angle integral).
            right=unit(np.cross(view,[0,1,0]))
            up=np.cross(view,right)
            r=p['radius']
            offsets5=r*.28*np.stack((right*0,right,-right,up,-up),axis=1)
            origins=center+view[:,None,:]*(4*r)+offsets5
            face,depth,_=world.cast(origins,-view[:,None,:],5.2*r)
            found=(face>=0)&(regions[face]==i)
            tri=xyz[face]
            normal=np.cross(tri[:,:,1]-tri[:,:,0],tri[:,:,2]-tri[:,:,0])
            front=np.sum(normal*view[:,None,:],axis=-1)>0
            visible=found&(front|mats[p['mat']]['two'])
            valid=visible.any(axis=1)
            obstruction=(face>=0)&(depth<4*r)&~found
            blockers=Counter(Path(m['mats'][j]).stem for j in materials[face[obstruction]])
            group={230:'String bulbs',736:'Wind lanterns',72:'Street glass',40:'Shop signs'}.get(len(ids),
                    'Building panels' if p['mat']==12 else 'Recessed / sign')
            rec=dict(index=i,group=group,owner=owner['name'],model=model,**p,
                    size=points.max((0,1))-points.min((0,1)),parts=groups[i],
                    supportedDirections=int(valid.sum()),supportByElevation=[float(valid[b].mean()) for b in band],
                    frontHits=int((found&front).sum()),backHits=int((found&~front).sum()),blockers=blockers.most_common(5))
            hits.append(rec)
    check(len(hits)==k,'Survey incomplete')
    summary={}
    for name in dict.fromkeys(h['group'] for h in hits):
        records=[h for h in hits if h['group']==name]
        areas=[h['area'] for h in records]
        summary[name]=dict(regions=len(records),connected=sum(len(h['parts']) for h in records),
              medianExtents=np.median([h['size'] for h in records],axis=0).round(4),
              areaRange=[min(areas),max(areas)],meanSupport=np.mean([h['supportByElevation'] for h in records],axis=0).round(3),
              minMaxViews=[fn(h['supportedDirections'] for h in records) for fn in (min,max)])
        print(name,summary[name],records[0]['blockers'][:3])
    put(out/'bistro.json',dict(source=m['sha'],files=paths,materials=mats,summary=summary,regions=hits))

def supports(out):
    doc=read(WORK/'inventory/bistro.json')
    mesh=read(BISTRO/'mesh/mesh.json')
    raw=BISTRO/'mesh/triangles.bin'
    pin(raw,doc['source'])
    xyz=np.memmap(raw,'<f4','r').reshape(mesh['count'],3,8)[:,:,:3]
    owners={e['id']:e for e in read(SHOW/'Assets/Scenes/Showcase/Bistro Night.gescene')['entities']}
    mats={}
    for i in [0,14,22,24,25]:
        path=SHOW/mesh['mats'][i][10:]
        d=read(path)
        check(d['emissive']==[0,0,0] and 'Emissive' not in d['bindings'],'Unexpected extra source')
        mats[i]=dict(path=path,sha256=sha(path),name=d['name'],two=d['doubleSided'],kind=d['kind'])
    parts={}
    for r in mesh['rows']:
        if r['mat'] not in (22,24,25):continue
        q=xyz[r['first']:r['first']+r['count']].reshape(-1,3)
        parts.setdefault(r['owner'],{})[r['mat']]=dict(
                triangles=r['count'],center=(q.min(0)+q.max(0))*.5,extent=np.ptp(q,axis=0))
    check(len(parts)==28,'Metal assemblies')
    rows=[]
    for r in doc['regions']:
        if r['group']!='Street glass':continue
        k=min(parts,key=lambda key:np.linalg.norm(parts[key][24]['center']-r['center']))
        found=parts.pop(k)
        error=np.linalg.norm(found[24]['center']-r['center'])
        height=found[22]['extent'][1]
        check(error<.15 and ((height<2.)==(25 not in found)),'Glass pairing')
        style='wall' if height<2. else 'post'
        rows.append(dict(region=r['index'],glass=r['owner'],assembly=owners[k]['name'],
            support=style,parts=found,offset=error,views=r['supportedDirections'],bands=r['supportByElevation']))
    result={}
    for style in ['wall','post']:
        selection=[r for r in rows if r['support']==style]
        heights=[r['parts'][22]['extent'][1] for r in selection]
        views=[r['views'] for r in selection]
        result[style]=dict(count=len(heights),height=[min(heights),max(heights)],views=[min(views),max(views)],
             metalTriangles=sorted(set(r['parts'][22]['triangles'] for r in selection)),
             meanBands=np.mean([r['bands'] for r in selection],axis=0))
    print(result)
    put(out/'supports.json',dict(materials=mats,parts=rows,summary=result))

if __name__=='__main__':
    (supports if sys.argv[1]=='mounts' else survey)(fresh(sys.argv[1]))
