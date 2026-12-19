"""Local provenance for the review. No staging, checkpoint, publication or edits to inputs."""
from paths import *
import zipfile,re,subprocess
changed=set("""GEngine/include/GEngine/Assets/Shaders/display.comp
GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag
GEngine/include/GEngine/Renderer/FrameSubmission.h
GEngine/include/GEngine/Renderer/SceneRenderResources.h
GEngine/src/Project/SceneDocument.cpp
GEngine/src/Project/SceneResourceInventory.h
GEngine/src/Project/SceneResourceInventory.inl
GEngine/src/Renderer/DirectionalLightmap.h
GEngine/src/Renderer/DirectionalLightmap.inl
GEngine/src/Renderer/FrameSubmission.cpp
GEngine/src/Renderer/HighFidelityLighting.inl
GEngine/src/Renderer/SceneRenderResources.cpp
GEngineEditor/src/ProjectEditorHost.cpp""".splitlines())
more={'GEngine/include/GEngine/Component/RenderComponents.h','GEngine/src/Renderer/EmissiveSurface.inl'}
def git(*args):
    return subprocess.check_output(['git','-c','safe.directory=C:/dev/GEngine-pre-editor',*args],cwd=root,stderr=subprocess.PIPE).decode().strip()
def pin(paths):
    result={}
    for path in sorted(set(paths)):
        assert path.is_file() and path.resolve()==path and path.is_relative_to(root),path
        result[path.relative_to(root).as_posix()]=sha(path)
    return result
def verify_build(log):
    data=log.read_text(encoding='utf-8-sig')
    assert 'Build succeeded.' in data and '0 Warning(s)' in data and '0 Error(s)' in data
    assert 'Release|x64' in data and re.search('Done Building Project [^\\n]*GEngine.sln" ',data)
    sln=(root/'GEngine.sln').read_text(encoding='utf-8-sig')
    projects=re.findall(r'^Project\("[^"]+"\) = "([^"]+)", "([^"]+\.vcxproj)", "([^"]+)"',sln,re.M)
    for name,p,idx in projects:
        assert idx+'.Release|x64.Build.0 = Release|x64' in sln
        assert 'Done Building Project "'+str(root/p)+'"' in data,name
    assert len(projects)==12
    return [v[0] for v in projects]
# The checkpoint combines three source histories. Later intake pins replace
# the original renderer pins only where the residency and Release work landed.
reports="""LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md
STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md
RENDERER_PERFORMANCE_SCALABILITY_OWNER_REVIEW.md
GPU_MEMORY_ARCHITECTURE_OWNER_REVIEW.md
gpu_residency/BISTRO_QUALIFICATION.md
gpu_residency/RESEARCH.md
gpu_residency/BUDGET.md
static_lighting_visibility/FOLLOW_UP_ROADMAP.md
lighting_transport/AUDIT.md
lighting_transport/DESIGN.md
lighting_transport/EVIDENCE.md
lighting_transport/LITERATURE.md
lighting_transport/PATCH_PLAN.md
lighting_transport/README.md
static_lighting_visibility/COMPARISONS.md
static_lighting_visibility/CONTACTS.md
static_lighting_visibility/COSTS.md
static_lighting_visibility/DETAILS.md
static_lighting_visibility/DIRECT.md
static_lighting_visibility/EDGES.md
static_lighting_visibility/FIELD.md
static_lighting_visibility/MATERIAL.md
static_lighting_visibility/OBSERVATIONS.md
static_lighting_visibility/QUALITY.md
static_lighting_visibility/README.md
static_lighting_visibility/SAMPLING.md""".splitlines()
def integrated_files():
    entry=read(lab/'entry/record.json')
    prior=read(here.parent/'renderer_performance/remediation.json')
    versions={**prior['source'],**entry['source'],'tools/runtime_assets.json':prior['package']}
    assert len(prior['source'])==55 and len(entry['source'])==14
    assert all(sha(root/name)==digest for name,digest in versions.items() if name not in changed|more)
    source=(changed|more|versions.keys())-{'GEngine.sln'}
    assert len(source)==62 and len(reports)==26
    return source

def inputs(build):
    room()
    entry=read(lab/'entry/record.json')
    assert git('branch','--show-current')=='pre-editor/refactor' and git('rev-parse','HEAD')==entry['head']
    assert git('diff','--cached','--name-only')==entry['index']==''
    assert sha(target)==entry['target'] and sha(day)==entry['day'] and sha(archive)==entry['archive']
    with zipfile.ZipFile(lab/'entry/installed-and-source.zip') as z:
        assert all(hashlib.sha256(z.read(k)).hexdigest()==h for k,h in entry['preserved'].items())
    delta={k for k,h in entry['preserved'].items() if not k.startswith('bin/') and sha(root/k)!=h}
    assert delta==changed,delta^changed
    assert not git('diff','--check','--',*sorted(changed|more))
    manifest=read(root/'tools/runtime_assets.json')['files']
    assert len(manifest)==entry['staged']
    assert all(sha(release/'assets'/k)==sha(root/f) for k,f in manifest.items())
    installation=[release/'assets'/k for k in manifest]
    installation.extend(f for f in editor.parent.iterdir() if f.suffix.lower() in ('.dll','.exe'))
    assert editor in installation
    for p in installation:
        k=p.relative_to(root).as_posix()
        if k in entry['preserved'] and p!=editor and p.name not in ('pbr_cascade_shadow.frag','display.comp'):
            assert entry['preserved'][k]==sha(p),p
    prior=lab/'controlDay/record.json'
    assert all(sha(k)==h for k,h in read(prior)['hashes'].items())
    originals=read(lab/'rigged/mesh/mesh.json')['inputs']
    assert originals['layout']==sha(lab/'rigged/layout.json')
    originals={assets/k:v for k,v in originals.items() if k!='layout'}
    assert all(sha(k)==h for k,h in originals.items())
    code=[root/k for k in sorted(integrated_files()|entry['source'].keys())]
    code+=[root/'tools/runtime_assets.json',root/'tools/directional_lightmap/bake.py',
           root/'tools/irradiance_bake/snapshot.py',lab.parent/'gpu-residency/device.py']
    code+=[k for k in here.iterdir() if k.suffix in ('.py','.cpp','.h','.inl','.glsl','.cmd','.css','.js','.json')]
    code+=[p for p in (lab.parent/'renderer-perf/remedy/original').iterdir() if p.name in ('imgui.ini','scene-views.txt','display.txt','ui-scale.txt')]
    mesh_assets=[p for p in originals if p!=day and p.suffix!='.geproject']
    assert len(mesh_assets)==3025
    print('Verified baseline, 304 installed assets, shared inputs and build.',flush=True)
    return dict(installed=pin(installation),shared=pin(originals),source=pin(code),solution=verify_build(lab/build),
                entry=entry['head'],archive=entry['archive'],owner=entry['target'],changes=sorted(changed|more))
def capture(build,scene,review,*folders):
    data=inputs(build)
    r=read(lab/scene/'record.json')
    product=pin([Path(k) for k in r['hashes']])
    assert len(product)==4 and all(product[Path(k).relative_to(root).as_posix()]==h for k,h in r['hashes'].items())
    docs=[here.parent/'BISTRO_NIGHT_OWNER_REVIEW.md',here/'gallery.html',*here.glob('*.md')]
    docs+=[here.parent/k for k in reports]
    docs+=[here.parent/'renderer_performance/remediation.json',here.parent/'RENDERER_PERFORMANCE_SCALABILITY_RELEASE_INTEGRATION.md']
    docs+=[lab/build,lab/scene/'record.json',lab/'entry/record.json',lab/'rigged/layout.json',lab/'rigged/physical.json']
    docs+=[lab/'rigged'/job/'binding.json' for job in ('full','radiance','treeFull')]
    recipe=Path(read(lab/'rigged/full/command.json')['cmd'][0])
    assert recipe.parent.parent==lab and sha(recipe)==read(recipe.parent/'build.json')['solve.exe']
    assert all(sha(here/k)==h for k,h in read(recipe.parent/'build.json').items() if k.endswith(('.h','.cpp')))
    docs+=[lab/'rigged/packed/codec.json',recipe.parent/'build.json',recipe]
    for label in folders:
        folder=lab/label
        assert folder.is_dir()
        docs.extend(p for p in folder.iterdir() if p.suffix in ('.png','.json','.log','.csv','.exr','.txt','.delta'))
    # Include every linked gallery file, including the earlier visual
    # controls. The supplied image lives in the separate reference library.
    gallery=read(lab/'deskLinks/check.json')
    assert not gallery['missing'] and all(sha(here/k)==h for k,h in gallery['hashes'].items())
    assert any(Path(k)==target for k in gallery['files'])
    for k in gallery['files']:
        image=Path(k)
        if image==target:continue
        assert image.is_relative_to(lab)
        docs.append(image)
    # Keep the ordinary build, captures and publication metadata distinct.
    # Only the recording's manifest, digest and settings enter the review.
    recording=lab/'recording'
    verified=[lab/k/'verify.json' for k in folders if k.startswith('recording/')]
    assert len(verified)==1
    video=read(verified[0])
    assert video['path']=='ShowcaseVideos/Final 60 Hz/Bistro_Night_High_Fidelity.mp4'
    assert video['hash']==sha(root/video['path']) and video['editor']==sha(editor)
    assert video['decoded']>300 and video['frameRate']==60 and video['board']['minFreeMiB']>=1024
    assert sha(recording/'release.json')==video['recordingInputs']
    take=root/video['captureSession']
    assert take.is_relative_to(recording) and read(take/'verified.json')['product']==r['hashes']
    docs.extend([recording/'release.json',recording/'capture-tools.json',root/video['path']])
    prior=recording/'prior-receipts.json'
    assert read(recording/'release.json')['priorReceipts']==sha(prior)
    assert all(sha(recording/k)==digest for k,digest in read(recording/'capture-tools.json').items())
    docs.extend([prior,recording/'browser/resources.json',recording/'menu-browser.png',
                 lab/'currentvideo/release.json',lab/'preResidency/FrameSubmission.cpp',
                 lab/'preResidency/GEngineEditor.exe',lab/'preResidency/pbr_cascade_shadow.frag'])
    docs.extend(take/k for k in ('capture.json','info.json','verified.json','pacing.json','open.csv','gpu-memory.csv',
                                  'passes-1.csv.clock.csv','requested-display.txt','requested-scene-views.txt','encoder.log'))
    measurements=read(lab/review/'report.json')
    assert any(d['mode']=='ordinary' and d['exe']==sha(editor) for d in measurements.values())
    data.update(product=product,evidence=pin(docs),free=room(),measurements=review,
                combined=sorted(integrated_files()),video=video['path'],verification=verified[0].relative_to(root).as_posix())
    write(lab/'candidate.json',data)
    print('Candidate identity',sha(lab/'candidate.json'),'free GiB',room()/2**30)
if __name__=='__main__':
    if len(sys.argv)==2:print(verify_build(lab/sys.argv[1]))
    else:capture(*sys.argv[1:])
