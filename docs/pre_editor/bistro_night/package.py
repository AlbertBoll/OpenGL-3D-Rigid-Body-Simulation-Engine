"""Assemble a new scene and its two pinned lighting payloads. Original files are read-only."""
from geometry import *
import struct
def make_scene(pose,tone):
    doc=layout()
    doc['sceneId']='b157d18e00002026'
    assert not any('camera' in e or 'light' in e or 'environment' in e for e in doc['entities'])
    v=doc['view']
    for key in ('localLightingProbe','reflectionVisibility','directionalLightmap','skyRotationDegrees'):
        v.pop(key,None)
    ev=pose['cafe']['ev']
    for i,(name,p) in enumerate(pose.items()):
        assert p['ev']==ev
        doc['entities'].append(dict(id='b157e1202600%04x'%i,name='Night | '+name.capitalize(),parent=None,
             camera=dict(farPlane=1000,nearPlane=.08,primary=i==0,projection='Perspective',verticalFovDegrees=p['fov'],
                         visibleLayers=4294967295,exposureEV=ev,toneMapping=tone),
             transform=dict(position=p['position'],rotationXYZW=p['rotationXYZW'],scale=[1,1,1])))
    v.update(backgroundType='Solid',backgroundColor=[0,0,0],skyVisible=False,skyIntensity=0,iblEnabled=False,iblIntensity=0,
             textureDetail='Full',textureAnisotropy=16,msaaSamples=4,shadowQuality='High',shadowFilter='ContactHardening',
             correlatedDirectSpecular=True,exposureEV=[ev]*4,toneMapping={'view'+str(i+1):tone for i in range(4)})
    return doc
def physical_bindings(solve,lighting,hierarchy):
    # For an Owner package, require exact generation data from all three passes.
    # No layout may borrow another scene's field, hierarchy or outgoing radiance.
    pins={}
    for role,path in [('solve',solve),('radiance',lighting),('bvh',hierarchy)]:
        expected=read(path/'binding.json')
        manifest=read(path/'command.json')
        assert expected['command']==sha(path/'command.json')
        cmd=manifest['cmd']
        assert Path(cmd[1])==lab and cmd[3]==role and sha(cmd[0])==manifest['exe'] and sha(cmd[2])==manifest['lib']
        assert all(sha(lab/f)==h for f,h in manifest['inputs'].items())
        assert all(sha(path/f)==h for f,h in expected['outputs'].items())
        if role=='solve':
            solution,executable=cmd[4:],manifest['exe']
            assert tuple(solution)==final_solve
        else:
            assert executable==manifest['exe']
        if role=='radiance':
            assert cmd[4:]==[solution[0],'0',solve.name,*solution[4:]]
        pins[role]=dict(folder=path.name,sha256=sha(path/'binding.json'))
    return pins

def package(label,data,reflection,cams,tone,mode='pilot',packed=None,bvh='tree2'):
    out=scratch(label,4)
    folder=lab/data
    assert mode in ('pilot','owner','edited') and label.isalnum() and label.isascii()
    pins=physical_bindings(folder,lab/reflection,lab/bvh) if mode!='pilot' else None
    if mode=='edited':
        edit=read(lab/'layout.json')
        doc=saved_scene(edit)
        name='Bistro Night - '+edit['name']
        assert edit['name'].isascii() and edit['name'].isalnum() and lab.name=='Edit'+edit['name']
    else:
        doc=make_scene(read(lab/cams/'poses.json'),tone)
        name='Bistro Night' if mode=='owner' else 'Bistro Night - '+label
    base=assets/'Assets/Directional Lightmaps'/(name+'.gelm')
    companion=base.with_suffix('.gehf')
    scene=assets/'Assets/Scenes/Bistro'/(name+'.gescene')
    project=assets/(name+'.geproject')
    assert assets.resolve()==assets and all(p.resolve()==p and not p.exists() for p in [base,companion,scene,project])
    staged=[out/f.name for f in (base,companion,scene,project)]
    assert all(p.resolve()==p and not p.exists() for p in staged)
    assert mesh['inputs'][day.relative_to(assets).as_posix()]==sha(day)
    assert mesh['inputs'].get('layout')==(sha(lab/'layout.json') if variant else None)
    files={k:h for k,h in mesh['inputs'].items() if k.startswith('Assets/') and assets/k!=day}
    assert all(sha(assets/p)==h for p,h in files.items())
    q=np.memmap(folder/'total.rgb','<f','r').reshape(-1,3)
    maps=np.fromfile(folder/'addresses.bin','<u4')
    patches=np.fromfile(folder/'patches.bin','<u4').reshape(-1,12)
    columns=np.fromfile(folder/'columns.bin','<u4').reshape(-1,2)
    ntri=mesh['count']
    double=np.empty(ntri,bool)
    for r in mesh['rows']:double[r['first']:r['first']+r['count']]=materials[r['mat']]['doubleSided']
    assert len(maps)==ntri+double.sum() and (folder/'samples.bin').stat().st_size==12*(len(q)+1)
    # Native spatial GELM0005 run directory. The base is an actual diffuse
    # solution, the average incident Q per triangle side, before albedo.
    w=2048
    h=((len(maps)+w*4-1)//(w*4))*4
    ids=np.arange(len(maps),dtype=np.uint32)
    index=0x80000000|((ids//w)<<12)|(ids%w)
    lanes=np.zeros(((ntri+15)//16)*16,np.uint32)
    lanes[:ntri]=1+double.astype('u4')*2
    lanes=lanes.reshape(-1,16)
    masks=(lanes<<(np.arange(16,dtype='u4')*2)).sum(axis=1,dtype='u4')
    count=((lanes>0).sum(1)+(lanes==3).sum(1)).astype('u4')
    start=(3*len(masks)+np.cumsum(count,dtype='u4')-count).astype('u4')
    table=np.stack((masks,masks,start),axis=1)
    first=maps.copy()
    many=(maps>>31)!=0
    first[many]=columns[patches[maps[many]&0x7fffffff,10],0]
    extra=[]
    mainCount=len(q)
    tileCount=0
    stream=folder
    if packed:
        stream=lab/packed
        vdc=read(stream/'codec.json')
        assert vdc['verifiedAll'] and vdc['sites']==len(q)
        for src,key in ((folder,'inputs'),(stream,'outputs')):
            assert all(sha(src/f)==h for f,h in vdc[key].items())
        extra.append(stream/'dictionary.bin')
        if vdc.get('wide'):stream=folder
    elif (folder/'directions.u32').exists():
        raise ValueError('The measured angular field must be packaged with its matching directory.')
    tile=folder/'refinement.bin'
    if tile.exists():
        magic,mainCount,width,steps=map(int,np.fromfile(tile,'<u4',4))
        tileCount=(tile.stat().st_size//4-5-len(patches))//2
        assert magic==0x314c5443 and mainCount+tileCount*(steps+1)**2==len(q)
        extra.append(tile)
    assert first[0]==0 and np.all(first[1:]>first[:-1]) and first[-1]<mainCount
    counts=np.diff(np.append(first,mainCount))
    assert np.isfinite(q).all() and q.min()>=0
    # Contact tiles overlap the chart. They add resolution, never flux.
    coarse=np.add.reduceat(q[:mainCount],first,axis=0)/counts[:,None]
    atlas=np.zeros((3,w*h,4),'<f2')
    atlas[0,:len(maps),:3]=coarse/.28209479
    assert np.isfinite(atlas).all()
    raw=json.dumps(doc,ensure_ascii=False,separators=(',',':'),allow_nan=False).encode()
    with staged[0].open('xb') as f:
        f.write(struct.pack('<8s8I',b'GELM0005',w,h,1,len(mesh['rows']),ntri,0,len(raw),len(files)))
        f.write(raw)
        for k,digest in sorted(files.items()):
            uri=('project://'+k).encode()
            f.write(struct.pack('<I',len(uri))+uri+bytes.fromhex(digest))
        for r in mesh['rows']:
            f.write(struct.pack('<Q5I32s',int(r['owner'],16),*r['key'],r['first'],r['count'],bytes.fromhex(r['hash'])))
        table.tofile(f);index.tofile(f);atlas.tofile(f)
    basePin=sha(staged[0])
    def words(path):
        assert path.stat().st_size%4==0
        return path.stat().st_size//4
    lights=folder/'lights.bin'
    sources=words(lights)//8
    offset=16+len(maps)
    column=offset+12*len(patches)
    lamps=column+2*len(columns)
    coeff=lamps+8*sources+sum(map(words,extra))
    links=3*(len(q)+1)
    size=coeff+links+words(stream/'visibility.u32')
    header=struct.pack('<16I',0x32564c53,4,size,ntri,table.size+len(maps),len(mesh['rows']),len(maps),len(q),
                       sources,len(patches),coeff,size,offset,column,lamps,links)
    nodes,faces,radiance=lab/bvh/'nodes.bin',lab/bvh/'faces.bin',lab/reflection/'outgoing.bin'
    assert words(radiance)==len(q) and words(faces)==ntri*12
    tree=struct.pack('<4I',0x32485642,words(nodes)//8,ntri,len(q))
    detail=4+words(nodes)+words(faces)+len(q)
    pin=hashlib.sha256()
    room(2+(88+4*(size+detail))//2**30)
    with staged[1].open('xb') as f:
        def push(bytes_):
            f.write(bytes_);pin.update(bytes_)
        def append(src):
            with src.open('rb') as inp:
                for b in iter(lambda:inp.read(1<<20),b''):push(b)
        push(struct.pack('<8s32s4I',b'GEHF0001',bytes.fromhex(basePin),size,detail,0,0))
        push(header)
        for path in [folder/'addresses.bin',folder/'patches.bin',folder/'columns.bin',lights,*extra,stream/'samples.bin',stream/'visibility.u32']:append(path)
        push(tree)
        for path in [nodes,faces,radiance]:append(path)
        f.write(pin.digest())
        assert f.tell()==88+4*(size+detail)
    uri=lambda p:'project://'+p.relative_to(assets).as_posix()
    doc['view'].update(directionalLightmap=dict(uri=uri(base),sha256=basePin,fallbackSkyScale=0),
                       lightingQuality='High Fidelity',lightingSha256=pin.hexdigest())
    with staged[2].open('x',encoding='utf8') as f:json.dump(doc,f,separators=(',',':'),allow_nan=False)
    descriptor=read(assets/'GEngine Showcase.geproject')
    descriptor.update(name=name,projectId=edit['projectId'] if mode=='edited' else 'b157d18e00002027',startupScene=uri(scene))
    write(staged[3],descriptor)
    # Expose a descriptor only after the data, scene and all new hashes
    # exist. Windows same-volume rename fails if a destination appears.
    if mode=='edited':saved_scene(edit)
    paths=[base,companion,scene,project]
    expected=[sha(p) for p in staged]
    assert os.name=='nt' and all(p.resolve()==p and not p.exists() for p in paths)
    for src,dst,digest in zip(staged,paths,expected):
        src.rename(dst)
        assert sha(dst)==digest
    record=dict(project=project,scene=scene,base=base,companion=companion,hashes={str(p):sha(p) for p in (project,scene,base,companion)},
        inputs=len(files),sources=sources,faces=ntri,sides=len(maps),sites=len(q),geometry=4*coeff,transport=4*(size-coeff),
        baseSites=mainCount,tiles=tileCount,packed=packed,reflection=4*detail,baseBytes=table.nbytes+index.nbytes+atlas.nbytes,
        lightingSha256=pin.hexdigest(),physical=pins,free=room())
    write(out/'record.json',record)
    print(record)
if __name__=='__main__':package(*sys.argv[1:])
