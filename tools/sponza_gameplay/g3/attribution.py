"""Attribute display changes using the held frames, the existing controls and G2 first hits."""
from compare_stock import c,G3
from pathlib import Path
import json,sys
np=c.np
Y=np.array([.2126,.7152,.0722])

def fixture_regions(name):
    # A bin touched by trim can also include other material. Report this
    # as a screen-region comparison, never as an isolated BRDF error.
    rows=c.geometry['rows']
    ids=np.flatnonzero(c.screen[:,0]==c.registration['labels'].index(name))
    owner=np.searchsorted(np.cumsum([r['count'] for r in rows]),c.hits[ids,0]//2,side='right')
    n=len(ids)-int(np.array([r['two'] for r in rows])[owner].sum())//2
    mat=np.array([r['material'] for r in rows])[owner[:n]]
    ix,iy=(c.screen[ids[:n],1:]//8).astype(int).T
    def mask(test):
        field=np.zeros((135,240),bool)
        field[iy[test],ix[test]]=True
        return field
    glass=mask(np.char.startswith(mat,'Milk glass'))
    return {m:mask(mat==m)&~glass for m in ['Patinated bronze','Gilt edge']}

def run(label,study,output):
    assert all(s.isalnum() for s in [label,study,output]) and output.startswith('attribution')
    d=G3/label
    held=G3/study
    quality=c.read(d/'quality.json')
    proof=c.read(held/'isolation.json')
    valid=np.zeros((135,240),bool)
    valid[28:-1,1:-1]=True
    result={}
    for name,short in c.views.items():
        path=c.G1/'reference' if name in c.old['views'] else c.W/'controls01'
        signal=path/(name+'.exr')
        before=c.W/'editor03'/(short+'.png')
        after=d/(short+'.png')
        view=quality['views'][name]
        assert [c.sha(p) for p in [signal,before,after]]==[view['linear'],view['g2'],view['g3']]
        ref=c.bins(c.agx(c.read_array(signal)))@Y
        values={k:c.bins(c.inside(c.read_array(p)))@Y for k,p in [('g2',before),('g3',after)]}
        groups=fixture_regions(name)
        if short=='grazing':
            groups['all']=valid
            for key,i in [('held',48),('opaqueUnpowered',49),('analyticOnly',50),('nearOnly',52)]:
                file=held/f'{i}.png'
                assert c.sha(file)==proof['readbacks'][file.name]
                values[key]=c.bins(c.read_array(file)*255.)@Y
            assert c.sha(held/'48.png')==c.sha(held/'5.png')
            changed=values['held']!=values['nearOnly']
            groups.update(affected=changed,unchanged=~changed)
            for k in ('g2','g3'):
                assert abs(abs(values[k][valid]-ref[valid]).mean()-view['comparison']['all'][k]['mae'])<.00001
        records={}
        for group,selection in groups.items():
            use=selection&valid
            if not use.any():continue
            records[group]=record=dict(n=int(use.sum()),target=float(ref[use].mean()))
            for k,v in values.items():
                diff=(v[use]-ref[use])
                record[k]=dict(mean=float(v[use].mean()),mae=float(abs(diff).mean()),bias=float(diff.mean()))
            print(short,group,record['n'],{k:round(record[k]['mae'],4) for k in values})
        result[name]=records
    out=dict(driver=c.sha(Path(__file__)),isolation=c.sha(held/'isolation.json'),quality=c.sha(d/'quality.json'),
             geometry=c.registration['geometry'],queries=c.registration['query'],pixels=c.registration['pixels'],views=result)
    with (G3/(output+'.json')).open('x') as f:json.dump(out,f,indent=2,allow_nan=False)
if __name__=='__main__':run(*sys.argv[1:])
