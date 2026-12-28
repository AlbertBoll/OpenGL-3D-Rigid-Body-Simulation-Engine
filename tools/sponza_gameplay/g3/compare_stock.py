"""Reuse G2's checked scene-linear images and the exact display transform."""
from pathlib import Path
import sys,json
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'g2'))
import compare as c
G3=c.W.parent/'gameplay-g3'
assert __debug__ and G3.resolve()==G3

def compare(label):
    assert label.isalnum() and label.startswith('editor')
    editor=G3/label
    assert c.read(editor/'cost.json')['clean']
    previous=c.W/'compare03/comparison.json'
    base=c.read(previous)['views']
    report={}
    for name,short in c.views.items():
        old=base[name]
        # scan() retains the G1 key internally and calls the second image
        # "g2". Make the actual identities explicit in the new comparison.
        new,_=c.scan(name,short,editor,c.W/'controls01')
        for k in ('g1','offline','config','resolution'):assert old[k]==new[k]
        assert old['g2']==c.sha(c.W/'editor03'/(short+'.png'))
        fields={}
        for group,a in old['comparisons'].items():
            b=new['comparisons'][group]
            assert a['count']==b['count'] and abs(a['target']-b['target'])<.00001
            fields[group]=dict(bins=a['count'],control=a['target'],g2=a['g2'],g3=b['g2'])
        report[name]=dict(g2=old['g2'],g3=new['g2'],linear=new['offline'],dimensions=new['resolution'],
            comparison=fields,difference=new['maxBaseDifference'])
        print(short,'MAE',*[round(fields['all'][k]['mae'],4) for k in ('g2','g3')])
    screen=c.inside(c.read_array(editor/'silk.png'))
    crop=screen[997:1133,1269:1451]
    paving=dict(rgb=crop.astype(float).mean((0,1)).tolist(),mean=float((crop@[.2126,.7152,.0722]).mean()),
                coverage=c.sha(c.W/'arcade01/packed.json'),control=c.sha(c.W/'arcade01/measurement.json'))
    print('Arcade',paving)
    data=dict(views=report,source=c.sha(Path(__file__)),protocol=c.sha(Path(c.__file__)),
              g2=c.sha(previous),config=c.sha(c.config),paving=paving)
    with (editor/'quality.json').open('x') as f:json.dump(data,f,indent=2,allow_nan=False)

if __name__=='__main__':compare(sys.argv[1])
