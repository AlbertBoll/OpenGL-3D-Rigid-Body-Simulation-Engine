"""Measure only scene-linear incident panoramas, without changing any diffuse transport."""
from pathlib import Path
import sys

HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'g2'))

if '--' in sys.argv:
    import night
    from night import np, read, sha, write

    out=Path(sys.argv[-1])
    assert out.parent==night.W.parent/'gameplay-g3' and out==out.resolve()
    plan=read(out.parent/'placement.json')
    q,settings=night.setup(out,'optix')
    # This is the same camera-only exclusion of paired analytic emitters and
    # powered panes as G2. Each ray includes lit surfaces or sky once.
    assert read(out/'lighting.json')==read(night.W/'plane001/lighting.json')
    w,h=plan['resolution']
    centers=np.array(plan['grid'])
    assert centers.shape==(130,3) and (w,h,plan['samples'])==(256,128,64)
    chunks=[]
    for start in range(0,len(centers),26):
        assert not (out.parent/'halt').exists()
        file=out/f'panorama-{start:03}.npy'
        block=q.atlas(centers[start:start+26],w,h,plan['samples']).reshape(-1,h,w,3)
        assert block.shape==(26,h,w,3) and np.isfinite(block).all() and block.min()>=0
        with file.open('xb') as f:
            np.save(f,block,allow_pickle=False)
        chunks.append(dict(file=file.name,sha=sha(file),peak=float(block.max()),mean=block.mean((0,1,2))))
        print('Radiance',start,block.shape,block.max(),block.mean(),flush=True)
    assert q.probe_paths==len(centers)*w*h*plan['samples']
    write(out/'captures.json',dict(plan=sha(out.parent/'placement.json'),lighting=sha(out/'lighting.json'),
        rays=q.probe_paths,script=sha(Path(__file__)),chunks=chunks,settings=settings))

elif __name__=='__main__':
    import guard, batch
    from guard import read, sha, ROOT
    G2=guard.W
    W=G2.parent/'gameplay-g3'
    SHOW=batch.show
    GAME=SHOW/'Assets/Scenes/Showcase/Sponza Night Gameplay.gescene'
    G2SCENE=G2/'package02/bound.gescene'

    def pin(path,expected):
        assert sha(path)==expected, path

    label=sys.argv[1]
    assert label.startswith('capture') and label.isalnum()
    pin(GAME,sha(G2SCENE))
    limited=read(G2/'dgeo/admitted.json')
    for p in batch.drivers:
        pin(p,limited['pins'][str(p)])
    for uri,h in read(G2/'dgeo/source.json')['inputs'].items():
        assert uri.startswith('project://Assets/')
        pin(SHOW/uri[10:],h)
    assert read(W/'placement.json')['source']==sha(GAME)
    guard.W=W
    cost=guard.job(label,guard.blend(Path(__file__),W/label),[Path(__file__),*batch.drivers,W/'placement.json',
        G2/'plane001/lighting.json',GAME],'trial',pending=512<<20)
    assert (W/label/'captures.json').is_file() and cost['minimum']['device']>1260
