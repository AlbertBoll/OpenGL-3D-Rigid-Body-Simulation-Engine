"""Parse the saved projects without importing them. Link the scoped ordinary variants."""
from compatibility import HERE,ROOT,W,G2,guard,read,sha,build,sys
from pathlib import Path

def run(compile_label,probe):
    assert probe.startswith('receivers') and probe.isalnum()
    exe=W/compile_label/'receivers.exe'
    inputs=build(HERE/'receivers.cpp',exe,'probebuild03','build05')
    show=ROOT.parent/'GEngine-LocalProjects/GEngineShowcase'
    review=W.parent/'unified-showcase/stage3c/reference-r3c/Review'
    shots=read(review.parent/'inspection.json')['files']
    old=read(G2.parent/'gameplay-g1/baseline.json')['paths']
    project=show/'GEngine Showcase.geproject'
    q6=review/'Sponza Night.geproject'
    assets=ROOT/'bin/Development/Release/assets'
    shader=assets/'Shaders/pbr_cascade_shadow.frag'
    assert sha(shader)==sha(ROOT/'GEngine/include/GEngine/Assets/Shaders'/shader.name)
    day=show/'Assets/Directional Lightmaps/Atrium-contactF.gehf'
    assert sha(day)==old[str(day)] and sha(project)==old[str(project)]
    args=[exe,assets,day,project,q6]
    inputs.extend([Path(__file__),shader,project,q6,day,review.parent/'inspection.json'])
    scenes=['Showcase/'+name for name in ['Sponza','Sponza Day Cinematic','Sponza Night Gameplay',
            'Bistro Day','Bistro Night','Emerald Square Day','Emerald Square Night']]
    scenes+=['Sponza/Sponza Day','Sponza/Sponza Night','Frozen Workloads/Sponza Day','Frozen Workloads/Sponza Night']
    for index,root,files in [(0,show,scenes),(1,review,['Sponza/Sponza Night','Sponza/Sponza Night Q6'])]:
        for name in files:
            uri='Assets/Scenes/'+name+'.gescene'
            scene=root/uri
            assert scene.resolve()==scene
            if index==1:expected=shots.get(uri,shots.get(str(Path(uri))))
            elif name.endswith('Night Gameplay'):expected=read(W/'install03/installed.json')['current']
            else:expected=old[str(scene)]
            assert sha(scene)==expected,(name,expected)
            obj=read(scene)
            args.extend([index,'project://'+uri,obj['sceneId'],len(obj['entities'])])
            inputs.append(scene)
    cost=guard.job(probe,args,inputs,'admit',pending=32*guard.M)
    text=(W/probe/'console.log').read_text(errors='replace')
    assert cost['minimum']['device']>1260 and text.count('Parsed project://')==13 and 'Retired live 0' in text
    print(text[-1500:])
if __name__=='__main__':run(*sys.argv[1:])
