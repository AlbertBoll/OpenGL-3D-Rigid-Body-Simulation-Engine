"""Controlled private variants use runtime predicates so GL reflects the original interface."""
from paths import *
def variants(probe,plan=None):
    source=lab/probe
    if plan is None:plan=ablation()
    stage(source,probe,plan)

def ablation():
    plan={
        'direct':[
            ('bounce+=a.weight[j]*q*max(0.,1.+2.*dot(slope,s.N));',
             'if(meGeometry[1]!=4u)bounce+=a.weight[j]*q*max(0.,1.+2.*dot(slope,s.N));'),
            ('broad+=a.weight[j]*q*max(0.,1.+2.*dot(slope,R));',
             'if(meGeometry[1]!=4u)broad+=a.weight[j]*q*max(0.,1.+2.*dot(slope,R));'),
            ('broad=mix(broad,reflected,emitter?mirror:1.-smoothstep(.12,.48,roughness));',
             'if(emitter || meGeometry[1]!=4u)broad=mix(broad,reflected,emitter?mirror:1.-smoothstep(.12,.48,roughness));')],
        'broad':[
            ('if(dot(g,R)>0.)mirror=','if(meGeometry[1]!=4u && dot(g,R)>0.)mirror='),
            ('if(roughness<.48 && dot(g,R)>0.){','if(meGeometry[1]!=4u && roughness<.48 && dot(g,R)>0.){')],
        'point':[
            ('s.alphaSquared+omega/(4.*PI)','s.alphaSquared+(meGeometry[1]!=4u?omega/(4.*PI):0.)')]
    }
    return plan
def stage(source,probe,plan):
    assert source.parent==lab
    for suffix,edits in plan.items():
        folder=scratch(probe+suffix)
        original=read(source/'metadata.json')
        for p in (source/'Release').rglob('*'):
            if not p.is_file():continue
            dst=folder/p.relative_to(source)
            dst.parent.mkdir(exist_ok=True,parents=True)
            if p.name!='pbr_cascade_shadow.frag':
                os.link(p,dst)
                continue
            s=p.read_text(encoding='utf8')
            for a,b in edits:
                assert s.count(a)==1
                s=s.replace(a,b)
            dst.write_text(s,encoding='utf8')
            original.update(change=suffix,sourceFragment=sha(p),fragment=sha(dst),edits=edits)
        assert original['change']==suffix
        write(folder/'metadata.json',original)
if __name__=='__main__':variants(sys.argv[1])
