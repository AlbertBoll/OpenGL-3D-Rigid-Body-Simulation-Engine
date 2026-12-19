"""Private performance trials. These variants require a validated compact VDC3 field.
The normal renderer continues to support wide tables. Never install a trial directly."""
from shader_trial import *

def between(s,a,b):
    i=s.index(a)
    return s[i:s.index(b,i)]

def specialize(s):
    # A shader program selected with prior knowledge of the verified file
    # format. The number of sources still comes from the file.
    return [(between(s,'    uint n=meCodes(book);\n    uint formatTag=','    for(int tap='),
             '    uint n=255u-meGeometry[8];\n    const bool colored=true,angular=true;\n'),
            (between(s,'        if(n>0u)continue;\n        uint begin=meTransport[k]', '        for(int layer=0;'),
             '    }\n    {\n')]

def advance(s):
    # Issue a second, contiguous box test before the result of the first
    # has arrived. Consume it only on descent. The normal escape links
    # remain authoritative. Never speculate past the final valid node.
    i='        uint k=4u+8u*i;\n        vec3 a=(mePoint(k)-p)*inv,b=(mePoint(k+3u)-p)*inv;'
    j='        uint leaf=meScene[k+7u];'
    return [(i,i+r'''
        uint next=4u+8u*min(i+1u,nodes-1u);
        vec3 ca=(mePoint(next)-p)*inv,cb=(mePoint(next+3u)-p)*inv;
        vec3 clo=min(ca,cb),chi=max(ca,cb);
        bool miss=max(max(0.,clo.z),max(clo.x,clo.y))>min(min(distanceToHit,chi.z),min(chi.x,chi.y));'''),
            (j,j+r'''
        if(leaf==0u && i<nodes){
            if(miss){i=meScene[next+6u];continue;}
            ++i;
            leaf=meScene[next+7u];
        }''')]

def batch(s):
    # A thread advances cheap sources until either the stream ends or an
    # aperture needs the costly projected GGX boundary integration. Keep
    # the same per-tap order when it resumes after the common boundary.
    before=between(s,'vec3 meSource(DirectSurface s,vec3 p,uint id,','\n#ifdef GENGINE_MESH_REFLECTIONS')
    args,body=before.split('){\n',1)
    prefix=body[:body.index('        if(weight>0.){')]
    boundary=between(body,'            // Equal projected area', '        }\n        flux+=spec*specularWeight;')
    suffix=body[body.index('        flux+=spec*specularWeight;'):]
    values='s,p,id,fraction,specularWeight,correction,tint'
    prepare=r'''struct PendingLobe {
    vec3 L,flux,spec,color;
    float nl,sine,shift,cap,gap,weight;
};
'''+args.replace('meSource','mePrepare')+r''',out PendingLobe pending){
    pending.weight=0.;
'''+prefix+r'''        if(weight>0.){
            vec3 chroma=tint!=0u ? unpackUnorm4x8(tint).rgb : meVector(k+4u);
            pending=PendingLobe(L,flux,spec,chroma,nl,sine,shift,cap,gap,weight);
            return vec3(0.);
        }
'''+suffix+r'''
vec3 meFinish(DirectSurface s,float specularWeight,PendingLobe pending){
    float nv=clamp(dot(s.N,s.V),0.,1.);
    float a2=s.alphaSquared;
    vec3 R=reflect(-s.V,s.N);
    vec3 L=pending.L,flux=pending.flux,spec=pending.spec;
    float nl=pending.nl,sine=pending.sine,shift=pending.shift,cap=pending.cap;
    float gap=pending.gap,weight=pending.weight;
'''+boundary+r'''    flux+=spec*specularWeight;
    return pending.color*flux;
}
'''+args+r'''){
    PendingLobe lobe;
    vec3 result=mePrepare('''+values+r''',lobe);
    if(lobe.weight>0.)result=meFinish(s,specularWeight,lobe);
    return result;
}
'''
    loop=between(s,'    for(;;){\n        if(consume.x)','    direct+=l0*a.weight.x;')
    newloop=loop.replace('    for(;;){','''    for(;;){
        PendingLobe lobe;
        bool done=false;
        for(;;){''').replace('if(code.x==0xffffffffu)break;', 'if(code.x==0xffffffffu){done=true;break;}')
    newloop=newloop.replace('meSource(s,p,code.x>>8u,x*x,specularWeight,code.y,code.z);',r'''mePrepare(s,p,code.x>>8u,x*x,specularWeight,code.y,code.z,lobe);
        if(lobe.weight>0.)break;''')
    newloop+=r'''        if(done)break;
        vec3 completed=meFinish(s,specularWeight,lobe);
        if(consume.x)l0+=completed;
        if(consume.y)l1+=completed;
        if(consume.z)l2+=completed;
        if(consume.w)l3+=completed;
    }
'''
    return [(before,prepare),(loop,newloop)]

def probes(name,key,*parts):
    assert parts[:2]==('Coverage','Gather') and name.isalnum()
    p=lab/name/'Release/assets/Shaders/pbr_cascade_shadow.frag'
    s=p.read_text(encoding='utf8')
    assert sha(p)=='994e2f77684dd5b80b2b72ccbb67ab83f7a4df50d8762abfdce42846b84a59f1'
    base=sum((candidates[k] for k in parts),[])
    for a,b in base:
        assert s.count(a)==1
        s=s.replace(a,b)
    edits={'Specialize':specialize,'Ahead':advance,'Batch':batch}
    variants(name,{key:base+edits[key](s)})
if __name__=='__main__':probes(*sys.argv[1:])
