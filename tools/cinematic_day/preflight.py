"""Preflight the published-to-disk, unbaked sources against LookDev-2A and the live Editor."""
import csv, math
from scene import *

def geometry():
    doc=inputs(SCENE)
    require('directionalLightmap' not in doc['view'] and 'reflectionVisibility' not in doc['view'],'Expected live scene')
    entities=doc['entities']
    lights=[e for e in entities if 'light' in e]
    require(len(lights)==1 and lights[0]['light']['kind']=='Directional','Only the sun')
    light=lights[0]['light']
    require(light['color']==recipe['beamColor'] and light['intensity']==recipe['beam'] and
        light['shadow']['sourceAngleDegrees']==recipe['diameter'] and light['shadow']['filter']=='ContactHardening','Sun')
    require(doc['view']['iblIntensity']==doc['view']['skyIntensity']==recipe['dome'],'Dome')
    v=Rotation.from_quat(lights[0]['transform']['rotationXYZW']).as_matrix()[:,2]
    require(np.max(abs(v-inspect['toward']))<1.e-6,'Toward')
    for uri0,proof in inputs(WORK/'scene02/links.json').items():
        f=local(uri0)
        require(f.samefile(proof['path']) and f.stat().st_size==proof['size'] and sha(f)==proof['sha256'],'Link')
    rows=inputs(WORK/'scene02/slots.json')
    casts=[]
    models={e['id']:e for e in entities if 'modelInstance' in e}
    max_world=0.
    patches=[]
    seen=set()
    for owner,e in models.items():
        bind=e['modelInstance']
        require(not bind['nodeEdits'] and not bind['overrides'] and not e['parent'],'Unmodeled placement')
        path=local(bind['model']['uri'])
        model=inputs(path)
        require(model['nodes'][0]['localMatrix']==np.eye(4).ravel().tolist(),'Non-identity node')
        gltf=inputs(path.parent/'Source'/model['primary'])
        buffers=[(path.parent/'Source'/b['uri']).read_bytes() for b in gltf['buffers']]
        pose=e['transform']
        trs=np.array([*pose['position'],*pose['rotationXYZW'],*pose['scale']],'<f4')
        trs[trs==0]=0
        r=Rotation.from_quat(trs[3:7]).as_matrix()*trs[7:]
        require(np.linalg.det(r)>0,'Mirrored placement')
        identity=np.array([0,0,0,0,0,0,1,1,1,1],'<f4')
        tag=b'' if np.array_equal(identity,trs) else b'T'+trs.tobytes()
        def data(i):
            buf=gltf['bufferViews'][gltf['accessors'][i]['bufferView']]['buffer']
            return unpack(gltf,buffers[buf],i)
        for part,binding in zip(gltf['meshes'][0]['primitives'],model['defaultBindings'],strict=True):
            row=rows[len(patches)]
            d=day['draws'][len(patches)]
            require(row['owner']==owner and binding['primitive']==row['primitive'] and row['material']==d['material'],'Draw slot')
            mat=inputs(local(binding['uri']))
            m=materials[row['material']]
            require(mat['id']==binding['id'] and m['two']==mat['doubleSided'] and m['metal']==mat['metallic'] and
                    mat['name']==d['material'].replace(' | ',' - '),'Material')
            response=mat['surfaceResponse']
            require(response['colorGain']==m['gain'] and response['colorCeiling']==m['limit'] and
                    response['sheen']==m['sheen'] and response['diffuseTransmission']==m['thin'] and
                    [mat['roughness'],response['roughnessBias'],response['roughnessFloor']]==m.get('curve',[m['rough'],0,0])
                    and not any(mat['emissive']),'Material response')
            seen.add(row['material'])
            idx=data(part['indices']).ravel()
            a=part['attributes']
            xyz=np.array(data(a['POSITION'])[idx],'<f4')
            q=stream[day['primitives'][d['primitive']]['sha256']]
            ii=ib[q['index']:q['index']+q['faces']].ravel()+q['vertex']
            require(np.array_equal(xyz,vb[ii,:3]) and np.array_equal(data(a['NORMAL'])[idx],vb[ii,3:6]),'XYZ or split normal')
            if q['signed']:
                require(np.array_equal(data(a['TEXCOORD_0'])[idx],vb[ii,6:8]) and
                     np.array_equal(data(a['TANGENT'])[idx,:3],vb[ii,8:11]) and
                     np.array_equal(data(a['_GE_BITANGENT'])[idx],bb[ii]),'Signed UV frame')
            xyz[xyz==0]=0
            shape=hashlib.sha256(xyz.tobytes()).digest()
            opaque=mat['kind']=='Standard'
            if opaque:casts.append(hashlib.sha256(shape+tag).digest())
            matrix=np.array(d['matrix'])
            delta=np.column_stack((r,trs[:3]))-matrix
            max_world=max(max_world,float(np.linalg.norm(xyz@delta[:,:3].T+delta[:,3],axis=1).max()))
            # Use the actual source transform of the solve. Raster placement was
            # checked separately above and uses the serialized GEngine TRS.
            world=(xyz@matrix[:,:3].T+matrix[:,3]).astype('<f4')
            patches.append(world)
            row.update(start=row['first'],gelm=row['first'],opaque=opaque,two=m['two'],shape=shape.hex())
    require(len(patches)==len(rows)==len(day['draws'])==415 and seen==set(materials) and max_world<.00003,'Draw closure')
    return dict(scene=NAME,total=day['faces'],mapped=day['faces'],rows=rows,opaqueDraws=len(casts),
                maxWorldMeters=max_world,key=digest(b''.join(sorted(casts)))),patches

def admission(out,live):
    session=WORK/live
    results=inputs(session/'exit.json')
    startup=inputs(session/'start.json')
    require(results['code']==0 and all(sha(ROOT/k)==v for k,v in startup['files'].items()),'Observed inputs')
    ledger=list(csv.DictReader((session/'gpu-memory.csv').open()))[-1]
    require(int(ledger['liveAtExit'])==int(ledger['refusals'])==0,'Lifetime')
    hdr=inputs(WORK/'units01/units.json')
    require(max(abs(v-1) for test in ('axial','horizontal','dome','combined') for v in hdr[test]['ratio'])<.003,'Units')
    errors={}
    for i,name in enumerate(['Upper Gallery','PhysCamera003','Moon Court']):
        vp=np.fromstring((session/f'{i}.vp').read_text(),sep=' ')
        errors[name]=float(np.max(abs(vp[:-1].reshape(4,4)-inspect['cameras'][name]['viewProjection'])))
        require(vp[-1]==0 and errors[name]<1.e-5,'Registered VP')
    require('1920x1080 4x MSAA, 16x AF' in (session/'scene.log').read_text(errors='replace'),'Viewport')
    free=min(int(results['boardMinimum'])<<20,(8192<<20)-int(ledger['peak']))
    # Worst grouping allowed at pack time. Page transfers for the HF
    # companion. Reserve a second complete base and GERV during transfer.
    reserve=1024<<20
    base=192<<20
    extra=384<<20
    gerv=28<<20
    projected=2*(base+gerv)+extra+(2<<20)
    require(free-projected>max(reserve,1260<<20),'Preflight headroom')
    require(shutil.disk_usage(ROOT).free>(40+12)<<30,'Disk before generation')
    require(sha(REF/'jobs/scene-day-final/Sponza Day Cinematic.blend')==inspect['sha256'],'Blend')
    inputs_live={uri(p):sha(p) for p in sorted((PROJECT/'Assets').rglob('*'))
                 if p.is_file() and p.suffix.lower() not in ['.gescene','.bmp']}
    report=dict(live=live,boardMinimumMiB=results['boardMinimum'],ledger=ledger,free=free,reserve=reserve,cap=[base,extra,gerv],
            withTransfers=projected,forecastFree=free-projected,volume=shutil.disk_usage(ROOT).free,registration=errors,
            sourceScene=sha(SCENE),sky=recipe['sky'],units=hdr,blend=inspect['sha256'],source=sha(SOURCE/'day.json'),
            inputs=inputs_live)
    meta,world=geometry()
    require(meta['total']==sum(len(p)//3 for p in world)==5323634,'Triangle total')
    with (out/'world.f32').open('xb') as f:
        for xyz in world:f.write(xyz.tobytes())
    meta.update(world=sha(out/'world.f32'))
    put(out/'input.gescene',SCENE.read_bytes())
    put(out/'meta.json',meta)
    put(out/'admitted.json',report)
    print('ADMITTED',len(inputs_live),'dependencies',meta['total'],'triangles',meta['maxWorldMeters'],'m',report['forecastFree']/(1<<20),'MiB forecast',flush=True)
if __name__=='__main__':admission(Path(sys.argv[1]),sys.argv[2])
