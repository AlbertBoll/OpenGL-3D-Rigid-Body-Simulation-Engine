from variant import *
def study(probe):
    file=lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag'
    src=file.read_text()
    decl='vec3 meEvaluate(DirectSurface s,vec3 p,float roughness) {'
    new=(here/'hemisphere.glsl').read_text()+'\n'+decl
    old=src[src.index('        // First angular moment of cosine'):src.index('        uint begin=meTransport')]
    first='    vec3 direct=vec3(0.),bounce=vec3(0.),broad=vec3(0.);'
    mapping='''    vec3 direct=vec3(0.);
    mat4x3 field=mat4x3(0.);'''
    taps='''        field+=outerProduct(weight*q,meFit(g,m));
'''
    finish=src[src.index('#ifdef GENGINE_MESH_REFLECTIONS\n    if(roughness<'):src.index('\n}\n#endif\n\nvoid main()')]
    result='''    vec3 bounce=max(field*meLambert(g,s.N),vec3(0.));
    MeshGloss lobe=meGloss(s,g);
    vec3 single=s.F0*lobe.albedo.x+lobe.albedo.y;
    // The remaining multiple-scattering fraction uses the broad field.
    float missing=max(0.,1.-lobe.albedo.x-lobe.albedo.y);
    vec3 repeated=missing*(s.F0+(1.-s.F0)/21.);
    vec3 multi=min(1.-single,single*repeated/max(1.-repeated,vec3(1.e-6)));
    vec3 broad=max(vec3(0.),s.F0*(field*lobe.base)+field*lobe.grazing);
#ifdef GENGINE_MESH_REFLECTIONS
    if(roughness<.48 && dot(g,R)>0.){
        bool emitter;
        vec3 reflected=meReflection(side,p,R,emitter);
        broad=mix(broad,reflected*single,emitter?mirror:1.-smoothstep(.12,.48,roughness));
    }
#endif
    return direct+((1.-single-multi)*s.diffuse*PI+multi)*bounce+broad;'''
    plan=[(decl,new),(first,mapping),(old,taps),(finish,result)]
    # Test whether a change in the diffuse term alone is justified.
    test='''        bounce+=weight*q*max(0.,dot(meFit(g,m),meLambert(g,s.N)));
        broad+=weight*q*max(0.,1.+2.*dot(m-g*dot(g,m),R));
'''
    variants(probe,{'hemi':plan,'tilt':[(decl,new),(old,test)]})
if __name__=='__main__':study(sys.argv[1])
