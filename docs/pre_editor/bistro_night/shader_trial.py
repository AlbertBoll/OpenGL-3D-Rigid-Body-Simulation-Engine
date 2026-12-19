"""Prepare isolated, paired Release shaders. The installed fragment is never changed by this tool."""
from variant import *
candidates={}
shade='    color=meEvaluate(surface,interpolateAtSample(fs_in.FragPos,gl_SampleID),roughness);'
candidates['Coverage']=[(shade,r'''    // Retain helper lanes for all material and normal derivatives. The
    // transport result itself feeds no derivative or texture coordinate.
    color=gl_HelperInvocation ? vec3(0.) :
        meEvaluate(surface,interpolateAtSample(fs_in.FragPos,gl_SampleID),roughness);''')]

walk=r'''    while(i<nodes){
        uint k=4u+8u*i;
        vec3 a=(mePoint(k)-p)*inv,b=(mePoint(k+3u)-p)*inv;
        vec3 lo=min(a,b),hi=max(a,b);
        if(max(max(0.,lo.z),max(lo.x,lo.y))>min(min(distanceToHit,hi.z),min(hi.x,hi.y))){
            i=meScene[k+6u];continue;
        }
        ++i;
        uint leaf=meScene[k+7u];'''
separate=r'''    while(i<nodes){
        // Group box tests into runs. Resume triangle work at the first
        // intersecting leaf. The escape links, order and ties are unchanged.
        uint leaf=0u;
        do{
            uint k=4u+8u*i;
            vec3 a=(mePoint(k)-p)*inv,b=(mePoint(k+3u)-p)*inv;
            vec3 lo=min(a,b),hi=max(a,b);
            bool miss=max(max(0.,lo.z),max(lo.x,lo.y))>min(min(distanceToHit,hi.z),min(hi.x,hi.y));
            i=miss ? meScene[k+6u] : i+1u;
            leaf=miss ? 0u : meScene[k+7u];
        }while(leaf==0u && i<nodes);'''
faces=r'''            if(side==owner || ((tag>>31u)!=0u && side+1u==owner))continue;
            vec3 e=mePoint(j+3u),g=mePoint(j+6u);
            vec3 h=cross(r,g);
            float det=dot(e,h);
            if(abs(det)<1.e-12 || (det<0. && (tag>>31u)==0u))continue;
            vec3 d=p-mePoint(j);
            float u=dot(d,h)/det;
            if(u<0. || u>1.)continue;
            vec3 q=cross(d,e);
            float v=dot(r,q)/det;
            if(v<0. || v+u>1.)continue;
            float t=dot(g,q)/det;
            if(t<=0. || t>=distanceToHit)continue;'''
flat=r'''            // One rejection point for the unmasked intersection. Keeping
            // both crosses independent exposes parallel work inside a leaf.
            vec3 e=mePoint(j+3u),g=mePoint(j+6u),d=p-mePoint(j);
            vec3 h=cross(r,g),q=cross(d,e);
            float det=dot(e,h);
            bool valid=abs(det)>=1.e-12;
            float divisor=valid?det:1.;
            float u=dot(d,h)/divisor;
            float v=dot(r,q)/divisor;
            float t=dot(g,q)/divisor;
            bvec4 front=bvec4(side!=owner,(tag>>31u)!=0u?side+1u!=owner:det>0.,valid,t>0.);
            if(!all(front) || !all(bvec4(u>=0.,u<=1.,v>=0.,v+u<=1.)) || t>=distanceToHit)continue;'''
candidates['Leaf']=[(walk,separate),(faces,flat)]

candidates['Gather']=[
    (r'''vec3 meEvaluate(DirectSurface s,vec3 p,float roughness) {''',r'''// Match only identical emitter records. Stencils keep separate sums in
// source order so visibility, directional offsets, and tint remain exact.
struct MeshCursor {
    uint t,end,next;
    uvec3 value;
};
void meAdvance(inout MeshCursor cursor,uint book,uint n,bool angular,bool colored) {
    uint t=cursor.t;
    if(t>=cursor.end){
        cursor.value=uvec3(0xffffffffu);
        return;
    }
    uint code=meByte(t++);
    uint correction=0u,tint=0u;
    if(colored && code==255u && meByte(t)==128u){
        tint=meByte(t+1u)|(meByte(t+2u)<<8u)|(meByte(t+3u)<<16u);
        t+=4u;
        code=meByte(t++);
    }
    if(angular && code==255u){
        correction=0x1000000u|meByte(t)|(meByte(t+1u)<<8u)|(meByte(t+2u)<<16u);
        t+=3u;
        code=meByte(t++);
    }
    uint pair;
    if(code<n)pair=meGeometry[book+code];
    else pair=(code-n)|(meByte(t++)<<8u);
    uint id=cursor.next+(pair&255u);
    cursor.next=id+1u;
    cursor.t=t;
    cursor.value=uvec3((id<<8u)|(pair>>8u),correction,tint);
}
MeshCursor meStart(uint site,float weight) {
    uint k=site*3u;
    return MeshCursor(meTransport[k],weight>0.?meTransport[k+3u]:0u,0u,uvec3(0));
}
void meGather(DirectSurface s,vec3 p,float specularWeight,uint book,uint n,bool angular,bool colored,
              MeshStencil a,inout vec3 direct) {
    MeshCursor a0=meStart(a.site.x,a.weight.x),a1=meStart(a.site.y,a.weight.y);
    MeshCursor a2=meStart(a.site.z,a.weight.z),a3=meStart(a.site.w,a.weight.w);
    vec3 l0=vec3(0.),l1=l0,l2=l0,l3=l0;
    bvec4 consume=bvec4(true);
    for(;;){
        if(consume.x)meAdvance(a0,book,n,angular,colored);
        if(consume.y)meAdvance(a1,book,n,angular,colored);
        if(consume.z)meAdvance(a2,book,n,angular,colored);
        if(consume.w)meAdvance(a3,book,n,angular,colored);
        uvec3 left=a0.value.x<=a1.value.x ? a0.value:a1.value;
        uvec3 right=a2.value.x<=a3.value.x ? a2.value:a3.value;
        uvec3 code=left.x<=right.x ? left:right;
        if(code.x==0xffffffffu)break;
        consume=bvec4(a0.value==code,a1.value==code,a2.value==code,a3.value==code);
        float x=float(code.x&255u)/255.;
        vec3 flux=meSource(s,p,code.x>>8u,x*x,specularWeight,code.y,code.z);
        if(consume.x)l0+=flux;
        if(consume.y)l1+=flux;
        if(consume.z)l2+=flux;
        if(consume.w)l3+=flux;
    }
    direct+=l0*a.weight.x;
    direct+=l1*a.weight.y;
    direct+=l2*a.weight.z;
    direct+=l3*a.weight.w;
}

vec3 meEvaluate(DirectSurface s,vec3 p,float roughness) {'''),
    (r'''        uint begin=meTransport[k],end=meTransport[k+3u];
        vec3 light=vec3(0.);
        if(n>0u){
            uint next=0u;
            for(uint t=begin;t<end;){
                uint code=meByte(t++);
                uint correction=0u,tint=0u;
                if(colored && code==255u && meByte(t)==128u){
                    tint=meByte(t+1u)|(meByte(t+2u)<<8u)|(meByte(t+3u)<<16u);
                    t+=4u;
                    code=meByte(t++);
                }
                if(angular && code==255u){
                    correction=0x1000000u|meByte(t)|(meByte(t+1u)<<8u)|(meByte(t+2u)<<16u);
                    t+=3u;
                    code=meByte(t++);
                }
                uint pair;
                if(code<n)pair=meGeometry[book+code];
                else pair=(code-n)|(meByte(t++)<<8u);
                uint id=next+(pair&255u);
                float x=float(pair>>8u)/255.;
                light+=meSource(s,p,id,x*x,1.-mirror,correction,tint);
                next=id+1u;
            }
        }else if(!angular && meGeometry[8]<=256u){
            for(uint t=begin;t<end;++t){
                uint pair=meTransport[links+t];
                float x=float((pair>>8u)&255u)/255.;
                light+=meSource(s,p,pair&255u,x*x,1.-mirror,0u,0u);
                float y=float(pair>>24u)/255.;
                if(y>0.)light+=meSource(s,p,(pair>>16u)&255u,y*y,1.-mirror,0u,0u);
            }
        }else{
            for(uint t=begin;t<end;t+=colored?4u:angular?3u:2u){
                uint correction=angular?meTransport[links+t+2u]:0u;
                uint tint=colored?meTransport[links+t+3u]:0u;
                light+=meSource(s,p,meTransport[links+t],uintBitsToFloat(meTransport[links+t+1u]),1.-mirror,correction,tint);
            }
        }
        direct+=light*weight;
    }
''',r'''        if(n>0u)continue;
        uint begin=meTransport[k],end=meTransport[k+3u];
        vec3 light=vec3(0.);
        if(!angular && meGeometry[8]<=256u){
            for(uint t=begin;t<end;++t){
                uint pair=meTransport[links+t];
                float x=float((pair>>8u)&255u)/255.;
                light+=meSource(s,p,pair&255u,x*x,1.-mirror,0u,0u);
                float y=float(pair>>24u)/255.;
                if(y>0.)light+=meSource(s,p,(pair>>16u)&255u,y*y,1.-mirror,0u,0u);
            }
        }else{
            for(uint t=begin;t<end;t+=colored?4u:angular?3u:2u){
                uint correction=angular?meTransport[links+t+2u]:0u;
                uint tint=colored?meTransport[links+t+3u]:0u;
                light+=meSource(s,p,meTransport[links+t],uintBitsToFloat(meTransport[links+t+1u]),1.-mirror,correction,tint);
            }
        }
        direct+=light*weight;
    }
    if(n>0u){
        for(int layer=0;layer<(overlap?2:1);++layer)
            meGather(s,p,1.-mirror,book,n,angular,colored,layer==0?a:tile,direct);
    }
''')
]

# If the entire projected aperture lies strictly above the horizon, the
# same sixteen segments have no clipped vertices. Leave a guard against
# round-off at tangency and retain the original path on crossing caps.
candidates['Horizon']=[(r'''    float sum=0.;
    for(int i=1;i<=16;++i){
        vec2 axis=circle[i&15];''',r'''    float sum=0.;
    if(nl>radius+1.e-4){
        for(int i=1;i<=16;++i){
            vec2 axis=circle[i&15];
            vec3 at=s.V+(L*k+radius*(axis.x*T+axis.y*B));
            sum+=meEdge(last,at,s.N,s.alphaSquared);
            last=at;
        }
        return clamp(sum/(2.*PI),0.,1.);
    }
    for(int i=1;i<=16;++i){
        vec2 axis=circle[i&15];''')]

# The rays two places apart are neighbors in azimuth at 4x MSAA. A
# previous triangle is only a search hint. Confirm the result by the
# original traversal and retry without the bound if no hit is found.
signature="vec3 meReflection(uint owner,vec3 p,vec3 r,out bool emitter){"
candidates['Seed']=[
    (signature,r'''float meEstimateLimit(uint face,vec3 p,vec3 r){
    if(face==0u)return 1.e30;
    vec3 e=mePoint(face+3u),g=mePoint(face+6u),d=p-mePoint(face);
    vec3 h=cross(r,g),q=cross(d,e);
    float det=dot(e,h);
    if(abs(det)<1.e-12)return 1.e30;
    float u=dot(d,h)/det,v=dot(r,q)/det,t=dot(g,q)/det;
    if(u<0. || v<0. || u+v>1. || t<=0.)return 1.e30;
    return min(1.e30,t+1.e-4*max(t,1.));
}
vec3 meReflection(uint owner,vec3 p,vec3 r,out bool emitter,inout uint hint){'''),
    ('    float distanceToHit=1.e30;', '    float distanceToHit=meEstimateLimit(hint,p,r);'),
    ('    uint i=0u;\n    while(i<nodes){','    for(;;){\n    uint i=0u;\n    while(i<nodes){'),
    ('            distanceToHit=t;','            distanceToHit=t;\n            hint=j;'),
    ('    if(nearest==0xffffffffu)return vec3(0.);',r'''    if(nearest!=0xffffffffu)break;
    if(distanceToHit>=1.e30)return vec3(0.);
    distanceToHit=1.e30;
    }'''),
    ('    const int count=14;','    uvec2 hints=uvec2(0);\n    const int count=14;'),
    ('        vec3 q=meReflection(owner,p,l,emitter);',r'''        uint hint=hints[j&1];
        vec3 q=meReflection(owner,p,l,emitter,hint);
        hints[j&1]=hint;'''),
    ('        vec3 reflected=meReflection(side,p,R,emitter);',r'''        uint hint=0u;
        vec3 reflected=meReflection(side,p,R,emitter,hint);''')
]

# Amortize random reads on apertures with angular or chromatic variation.
# After an angular escape the validator guarantees at least four bytes
# (XYZ plus a pair code, or marker plus RGB) in the receiver list.
candidates['Prefix']=[
    ('struct MeshCursor {',r'''uint meFour(uint offset){
    uint k=meGeometry[15]+(offset>>2u);
    uint shift=(offset&3u)*8u;
    uint value=meTransport[k]>>shift;
    if(shift!=0u)value|=meTransport[k+1u]<<(32u-shift);
    return value;
}
struct MeshCursor {'''),
    (r'''    if(colored && code==255u && meByte(t)==128u){
        tint=meByte(t+1u)|(meByte(t+2u)<<8u)|(meByte(t+3u)<<16u);
        t+=4u;
        code=meByte(t++);
    }
    if(angular && code==255u){
        correction=0x1000000u|meByte(t)|(meByte(t+1u)<<8u)|(meByte(t+2u)<<16u);
        t+=3u;
        code=meByte(t++);
    }''',r'''    if(angular && code==255u){
        uint word=meFour(t);
        if(colored && (word&255u)==128u){
            tint=word>>8u;
            t+=4u;
            code=meByte(t++);
            if(code==255u)word=meFour(t);
        }
        if(code==255u){
            correction=0x1000000u|(word&0xffffffu);
            code=word>>24u;
            t+=4u;
        }
    }''')
]

def tune(base,tag,*parts):
    assert base.isalnum() and tag.isalnum() and parts
    changes=sum((candidates[part] for part in parts),[])
    variants(base,{tag:changes})
if __name__=='__main__':tune(*sys.argv[1:])
