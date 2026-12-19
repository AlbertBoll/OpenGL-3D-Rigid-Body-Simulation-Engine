"""Separate authored zero roughness from the finite-width GGX integrator."""
from variant import *
def study(probe):
    frag=(lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag').read_text()
    p=frag.index('    // For a nearly delta lobe')
    q=frag.index('#endif',p)
    ref=frag.index('    if(roughness<.48)',q)
    end=frag.index('#endif',ref)
    transition="""    // Zero roughness is a delta distribution. Below the minimum GGX
    // width, interpolate in slope space between the traced mirror and
    // the narrowest finite lobe. The same weight removes emitter energy
    // from the direct path so each light is integrated only once.
    if(dot(g,R)>0.)mirror=1.-smoothstep(0.,.045*.045,roughness*roughness);
"""
    reflect="""    if(roughness<.48 && mirror<1.)
        spec=mix(spec,meGlossyRay(s,side,p,g),1.-smoothstep(.12,.48,roughness));
    if(mirror>0.){
        bool emitter;
        vec3 reflected=meReflection(side,p,R,emitter);
        spec=mix(spec,reflected*meFresnel(s,s.N),mirror);
    }
"""
    edits=[
        (frag[p:q],transition),
        ('float alpha=max(.045,roughness);','float alpha=clamp(roughness,0.,1.);'),
        ('vec3 meGlossyRay(DirectSurface s,uint owner,vec3 p,vec3 g,float mirror)',
         'vec3 meGlossyRay(DirectSurface s,uint owner,vec3 p,vec3 g)'),
        ('sum+=q*meFresnel(s,h)*(G*(emitter?mirror:1.));',
         'if(!emitter)sum+=q*meFresnel(s,h)*G;'),
        (frag[ref:end],reflect)]
    variants(probe,{'delta':edits,'double':edits+[('const int count=7;','const int count=14;')]})
def evidence(tag):
    from geometry import materials,names,np
    from PIL import Image
    out=scratch(tag)
    records={}
    for key in (50,83,110):
        mat=materials[key]
        mr=mat['bindings']['Roughness']
        assert mr['channel']=='G' and mat['roughness']==1
        src=assets/read(assets/mr['uri'][10:])['source'][10:]
        a=np.asarray(Image.open(src))[:,:,1]
        records[names[key]]=dict(pin=sha(src),image=src.name,minimum=int(a.min()),maximum=int(a.max()),
            exactZero=int((a==0).sum()),underSlope=int((a<255*.045).sum()),total=a.size)
    write(out/'result.json',records)
    print(records)
if __name__=='__main__':study(sys.argv[1]);evidence(sys.argv[2])
