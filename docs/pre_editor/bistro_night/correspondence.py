"""Prove that the EXRs and review use the same scene independently of GEngine's baked data."""
from paths import *
def common(doc):
    view=doc['view']
    assert view['lightingQuality']=='High Fidelity'
    assert view['directionalLightmap']['fallbackSkyScale']==0 and len(view['lightingSha256'])==64
    assert not any(k in view for k in ('localLightingProbe','reflectionVisibility','irradianceField'))
    assert not view['skyVisible'] and not view['iblEnabled'] and view['backgroundColor']==[0,0,0]
    assert not any('environment' in e or 'light' in e for e in doc['entities'])
    for field in ('directionalLightmap','lightingSha256'):del view[field]
    return doc
def compare(tag,offline,pilot,final):
    out=scratch(tag)
    ref=lab/offline
    run=read(ref/'run.json')
    previous=lab/pilot
    control=read(previous/'record.json')
    scene=Path(control['scene'])
    old=previous/'retained'/scene.name
    assert sha(old)==control['hashes'][str(scene)]
    review=read(lab/final/'record.json')
    current=Path(review['scene'])
    assert sha(current)==review['hashes'][str(current)]
    document=common(read(current))
    assert common(read(old))==document
    canonical=hashlib.sha256(json.dumps(document,sort_keys=True,separators=(',',':')).encode()).hexdigest()
    assert run['script']==sha(here/'reference.py')==read(ref/'launch.json')['script']
    assert run['size']==[1920,1080] and run['spp']==256 and run['bounces']==6
    assert run['cameras']==read(lab/'bookmarks/matched.json')
    cameras={k['name']:k for k in document['entities'] if 'camera' in k}
    poses=read(lab/'bookmarks/poses.json')
    assert len(poses)==len(cameras)
    for k,pose in poses.items():
        c=cameras['Night | '+k.capitalize()]
        assert all(c['transform'][field]==pose[field] for field in ('position','rotationXYZW'))
        assert c['camera']['verticalFovDegrees']==pose['fov'] and c['camera']['exposureEV']==pose['ev']==8
        assert c['camera']['toneMapping']=='Filmic' and pose==run['cameras'][k]
    mesh=read(lab/'rigged/mesh/mesh.json')
    assert run['counts']==mesh['counts']
    shared={k:v for k,v in mesh['inputs'].items() if k not in ('layout',day.relative_to(assets).as_posix())}
    assert len(shared)==review['inputs']+1 and all(sha(assets/k)==v for k,v in shared.items())
    assert run['inputs']=={**shared,scene.relative_to(assets).as_posix():sha(old)}
    hashes={k:sha(ref/(k+'.exr')) for k in run['cameras']}
    write(out/'result.json',dict(
        pilot=dict(file=old,sha256=sha(old)),delivered=dict(file=current,sha256=sha(current)),
        omitted=['view.directionalLightmap','view.lightingSha256'],common=canonical,
        inputs=len(shared),counts=mesh['counts'],cameras=len(cameras),matched=len(hashes),
        exr=hashes,manifest=sha(ref/'run.json'),entry=sha(lab/'rigged/mesh/mesh.json')))
    print('Same scene except baked payload references.',len(shared),'inputs,',len(cameras),'cameras,',len(hashes),'offline frames.')
if __name__=='__main__':compare(*sys.argv[1:])
