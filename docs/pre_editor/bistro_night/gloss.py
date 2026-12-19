"""Separate the effect of convolving the reflected radiance from changes in visibility or bounce data."""
from variant import *
def create(probe,*options):
    source=(lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag').read_text()
    decl='vec3 meEvaluate(DirectSurface s,vec3 p,float roughness) {'
    function=(here/'gloss.glsl').read_text()
    start=source.index('#ifdef GENGINE_MESH_REFLECTIONS\n    if(roughness<')
    stop=source.index('\n}\n#endif\n\nvoid main()',start)
    original=source[start:stop]
    a,b=original.split('    return direct+')
    a=a[a.index('    float f=1.-clamp'):]
    replace=a+'''    vec3 spec=F*broad;
#ifdef GENGINE_MESH_REFLECTIONS
    if(roughness<.48)
        spec=mix(spec,meGlossyRay(s,side,p,g,mirror),1.-smoothstep(.12,.48,roughness));
#endif
    return direct+(1.-F)*s.diffuse*PI*bounce+spec;'''
    plan={}
    for count in options:
        assert 0<int(count)<=64
        version=function.replace('int count=3;','int count='+count+';')
        state='#ifdef GENGINE_MESH_REFLECTIONS\n'+version+'\n#endif\n\n'+decl
        plan['spec'+count]=[(decl,state),(original,replace)]
    variants(probe,plan)
if __name__=='__main__':create(*sys.argv[1:])
