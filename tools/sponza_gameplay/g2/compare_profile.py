"""Repeat the registered G2 comparisons after specializing the renderer. Reuse checked control images."""
from compare import *

def measure(control,first,last,label,folder):
    assert all(k.isalnum() for k in (control,first,last,label,folder))
    assert first.startswith('editor') and last.startswith('editor') and first!=last
    assert label.startswith('compare') and folder.startswith('compare') and not (W/label).exists()
    baseline=W/folder/'comparison.json'
    prior=read(baseline)
    assert prior['script']==sha(HERE/'compare.py') and prior['editor']==first
    assert prior['old']==sha(G1/'matched.json') and prior['lut']==sha(lut) and prior['shader']==sha(shader)
    assert prior['transfer']==sha(config) and prior['ocio']==ocio.__version__
    assert read(W/last/'cost.json')['clean'] and read(W/control/'cost.json')['code']==0
    assert shutil.disk_usage(W).free>40<<30
    current={}
    region=np.s_[183:1308,196:2364]
    records={}
    for name,stem in views.items():
        old=prior['views'][name]
        row,rgb=scan(name,stem,W/last,W/control)
        image=W/folder/(stem+'-control.png')
        before=W/first/(stem+'.png')
        after=W/last/(stem+'.png')
        assert all(row[k]==old[k] for k in ('g1','offline','config','resolution','maxBaseDifference'))
        assert old['render']==sha(image) and abs(read_array(image)*255.-rgb).max()<.501
        assert old['g2']==sha(before)
        row['render']=old['render']
        current[name]=row
        d=np.rint(abs(read_array(before)[region]-read_array(after)[region])*255.)
        y,x,c=map(int,np.unravel_index(d.argmax(),d.shape))
        records[name]=dict(before=old['g2'],after=row['g2'],rgb=d.mean(axis=(0,1)).tolist(),maximum=int(d.max()),
            peak=[x+196,y+183,c],nonzero=int((d.max(2)>0).sum()),over8=int((d.max(2)>8).sum()))
        print(name,records[name]['maximum'],row['comparisons']['all']['g2']['mae'],flush=True)
    timings=read(W/last/'timings.json')
    windows=timings['windows']
    assert all(r['count']==r['gpuFrames'] and not r['gpuMissing'] for r in windows.values())
    area=np.s_[185:1309,193:2367]
    a=read_array(W/last/'floor.png')
    b=read_array(W/last/'recall.png')
    glint=read(W/last/'glint.json')
    x,y,r,t=glint['client']
    motion=glint['observations']
    stable=dict(recall=sha(W/last/'recall.png'),glint=sha(W/last/'glint.json'),
          exactPose=bool(np.array_equal(a[area],b[area])),exactReflection=bool(np.array_equal(a[y:t,x:r],b[y:t,x:r])),
          bounds=[193,185,2174,1124],centroids=[motion[i]['centroid'] for i in [0,12,-1]],
          range=[min(v['centroid'] for v in motion),max(v['centroid'] for v in motion)])
    info={**prior,'editor':last,'views':current,'controls':folder,'firstSession':first,'first':sha(baseline),
          'driver':sha(Path(__file__)),'timings':sha(W/last/'timings.json'),'stability':stable,'profileDelta':records,
          'profileBounds':[196,183,2168,1125],'intervals':sum(v['count'] for v in windows.values()),
          'over30':sum(v['over30'] for v in windows.values()),'maxMs':max(v['ms']['max'] for v in windows.values())}
    print(stable,info['intervals'],info['over30'],info['maxMs'])
    (W/label).mkdir()
    with (W/label/'comparison.json').open('x') as fp:json.dump(info,fp,indent=1,allow_nan=False)
if __name__=='__main__':measure(*sys.argv[1:])
