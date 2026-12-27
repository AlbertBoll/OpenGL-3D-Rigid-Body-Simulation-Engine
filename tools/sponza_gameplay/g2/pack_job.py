"""Bound the final write with the same host, disk and board monitor as placement."""
from guard import *
def run(key):
    assert key.startswith('package') and key.isalnum()
    inp=W/'dgeo/admitted.json'
    decision=read(inp)
    assert decision['go']
    budget=decision['storage']
    inside=[HERE/name for name in ('collect.py','encode.py','stencil.py','streams.py','layout_input.py','variance.py','spread.py')]
    sources=[inp,W/'additional/plan.json',W/'complete/structure.json',*(W/k/'result.json' for k in decision['jobs'])]
    sources.extend([W/'additional/result.json',W/'averages/assessment.json',W/'variance/plan.json',
                    W/'variance/result.json',W/'bandmean/assessment.json',W/'spread/plan.json',
                    W/'spread/result.json',W/'refined/assessment.json'])
    pending=budget['package']+budget['review']
    job(key,[sys.executable,'-B',HERE/'encode.py','emit',W/key],inside+sources,'layout',pending=pending)
    proof=read(W/key/'package.json')
    assert proof['inputs']==sha(inp) and proof['config']==sha(W/'complete/structure.json')
    print('Verified complete file lengths',proof['baseBytes'],proof['highBytes'],proof['scene'])
if __name__=='__main__':run(sys.argv[1])
