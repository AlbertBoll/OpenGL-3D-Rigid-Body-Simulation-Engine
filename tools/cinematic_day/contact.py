"""Apply the Day small-clearance remedy only to sites near actual geometry."""
from field import *
HERE=Path(__file__).resolve().parent
JOBS=['planes','cellplan','baseplan']
LABELS=['planehf','cellhf','basehf']

def prepare_tight(out,scan):
    source=closure()
    folder=W/scan
    assert read(folder/'cost.json')['code']==0
    assert read(W/'full01/exit.json')['boardMinimum']>1260
    assert read(W/'allshape2/structure.json')['forecastFree']>max(1260<<20,source['reserve'])
    job=read(folder/'job.json')
    desc=read(W/'nearbuild/native.json')
    assert desc['exe']['inspect']==job['exe']==sha(W/'nearbuild/inspect.exe')
    assert all(sha(ROOT/file)==pin for file,pin in desc['pins'].items())
    picked=[];indexes=[]
    for i,(name,label) in enumerate(zip(JOBS,LABELS)):
        sites=W/name/'sites.npy'
        assert sha(sites)==read(W/name/'plan.json')['sites']
        points=np.load(sites,mmap_mode='r')
        assert job['cmd'][-6+2*i:][:2]==['../'+name+'/sites.npy',str(len(points))]
        test=folder/('contact%d.bin'%i)
        ids=np.fromfile(test,'<u4').reshape(-1,2)
        assert (np.diff(ids[:,0].astype('i8'))>0).all() and ids[:,1].max()<N
        assert not len(np.intersect1d(ids[:,0],np.load(W/'tail01'/label/'averages.npz')['index']))
        picked.append(points[ids[:,0]])
        indexes.append(dict(name=name,table=test.name,hash=sha(test),count=len(ids)))
    plan(out,np.concatenate(picked),contact=True,source=sha(geo/'admitted.json'),scan=scan,
         indexes=indexes,driver=sha(HERE/'near.py'),solver=sha(HERE/'solve.py'),geometryTool=job['exe'])

if __name__=='__main__':prepare_tight(Path(sys.argv[1]),*sys.argv[2:])
