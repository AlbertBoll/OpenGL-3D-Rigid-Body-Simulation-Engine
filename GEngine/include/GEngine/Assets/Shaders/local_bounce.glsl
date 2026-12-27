// One page covers 2 x 2 x 2 world-space probes. The surface scatter and
// final receiver must use the same address, plane and visibility conventions.
uint geLocalAddress(uvec3 cell)
{
    uvec3 q=cell>>1u;
    uvec3 n=(geFieldGrid.xyz+1u)>>1u;
    uint page=geFieldWords[q.x+n.x*(q.y+n.y*q.z)];
    uint lane=(cell.x&1u)|((cell.y&1u)<<1u)|((cell.z&1u)<<2u);
    return page==0u?0u:page+18u*lane;
}
vec3 geReturnedRadiance(uint address)
{
    uint word = geFieldWords[address];
    // RGBE stores a biased binary exponent. Zero denotes black.
    return unpackUnorm4x8(word).rgb*uintBitsToFloat((max(1u,word>>24u)-1u)<<23u);
}
vec3 gePlaneNormal(uint packedNG)
{
    vec2 q=unpackSnorm2x16(packedNG);
    vec3 n=vec3(q,1.-abs(q.x)-abs(q.y));
    if(n.z<0.)n.xy=(1.-abs(q.yx))*mix(vec2(-1.),vec2(1.),greaterThanEqual(q,vec2(0)));
    return normalize(n);
}
// Local clipping planes describe the open region about a probe. Include
// both signs for slanted surfaces, then fade the support continuously into
// the barrier. A value of 1023 lies beyond the farthest possible query.
float geLocalSupport(uint address,uint tag,vec3 v,out vec3 reach,out uint code){
    uint h=address+12u, other=geFieldWords[h+4u];
    code=other>>30u;
    vec3 pos=vec3((uvec3(tag)>>uvec3(0,10,20))&1023u);
    vec3 neg=vec3((uvec3(other)>>uvec3(0,10,20))&1023u);
    vec3 a=v,b=v;
    reach=abs(v);
    if((tag&0x40000000u)!=0u){
        uvec3 slope=uvec3(geFieldWords[h],geFieldWords[h+1u],geFieldWords[h+2u]);
        if(code!=0u)slope=mix(uvec3(0),slope.xxx,equal(uvec3(code),uvec3(1,2,3)));
        vec4 x=unpackSnorm4x8(slope.x);
        vec4 y=unpackSnorm4x8(slope.y);
        vec4 z=unpackSnorm4x8(slope.z);
        a+=vec3(x.x,y.x,z.x)*v.yzx;
        a+=vec3(x.y,y.y,z.y)*v.zxy;
        b+=vec3(x.z,y.z,z.z)*v.yzx;
        b+=vec3(x.w,y.w,z.w)*v.zxy;
        reach=min(reach,max(vec3(0),mix(a,-b,lessThan(v,vec3(0)))));
    }
    vec3 clearance=min(pos-320.*a,neg+320.*b);
    return smoothstep(0.,10.,min(clearance.x,min(clearance.y,clearance.z)));
}
void geLocalCorner(uint base,uvec3 corner,vec3 f,vec3 bias,vec3 normal,uvec3 nAxis,vec3 weights,
                   bool split,vec3 aWeight,vec3 bWeight,inout vec3 sum,inout float scale,
                   inout vec3 front,inout vec3 back)
{
    vec3 v = f-vec3(corner);
    float facing = smoothstep(split?0.:-.25,.25,dot(bias,bias-v)*float(geFieldGrid.w));
    if(base==0u || facing==0.)return;
    uint tag=geFieldWords[base+15u];
    if((tag&0x80000000u)==0u)return;
    vec3 reach;uint frame;
    float support=geLocalSupport(base,tag,v,reach,frame);
    if(support==0.)return;
    // Compare like coordinates at a corner. A diagonal path may
    // legitimately exceed every axial distance to the nearest wall.
    uvec3 axis=uvec3(6,8,10)+corner;
    vec2 mx=unpackHalf2x16(geFieldWords[base+axis.x]);
    vec2 my=unpackHalf2x16(geFieldWords[base+axis.y]);
    vec2 mz=unpackHalf2x16(geFieldWords[base+axis.z]);
    vec3 mean=vec3(mx.x,my.x,mz.x);
    vec3 variance=max(vec3(mx.y,my.y,mz.y)-mean*mean,vec3(.0001));
    vec3 excess=max(reach-mean,vec3(0));
    vec3 vis=variance/(variance+excess*excess);
    float visibility=min(vis.x,min(vis.y,vis.z));
    vec3 t = 1.-abs(v);
    // A probe at the query point needs no segment visibility test.
    float w = t.x*t.y*t.z*facing*visibility*visibility*visibility*support;
    mat3 a=mat3(geReturnedRadiance(base+nAxis.x),
                geReturnedRadiance(base+nAxis.y),
                geReturnedRadiance(base+nAxis.z));
    vec3 value=a*weights;
    vec3 x,y;
#ifdef GE_SCATTER
    {
#else
    if(split){
#endif
        mat3 b=mat3(geReturnedRadiance(base+(nAxis.x^1u)),
                    geReturnedRadiance(base+(nAxis.y^1u)),
                    geReturnedRadiance(base+(nAxis.z^1u)));
        x=a*aWeight+b*bWeight;
#ifdef GE_SCATTER
        // F(n)-F(-n) is linear in n. Recover that term from opposite
        // faces and retain the measured even energy at the axes.
        vec3 odd=(a-b)*abs(normal);
        vec3 even=(a+b)*weights;
        value=.5*(max(abs(odd),even)+odd);
#endif
        y=a*bWeight+b*aWeight;
    }
    // Keep the axis result except inside the angular cap around the
    // extra measured direction. Blend continuously to its exact anchor.
    if(frame!=0u){
        vec3 g=gePlaneNormal(geFieldWords[base+13u]);
        vec3 absG=abs(g);
        float major=max(absG.x,max(absG.y,absG.z));
        float span=1./max(1e-7,1.-major-2e-6);
        vec3 exact=geReturnedRadiance(base+14u);
        value=mix(value,exact,clamp((dot(normal,g)-major)*span,0.,1.));
        if(split){
            float cosG=dot(bias,g)*float(geFieldGrid.w);
            vec2 l=clamp((vec2(cosG,-cosG)-major)*span,0.,1.);
            x=mix(x,exact,l.x);
            y=mix(y,exact,l.y);
        }
    }
    if(split){
        front+=w*x;
        back+=w*y;
    }
    sum+=w*value;
    scale += w;
}
// The open form of the existing field block carries only the live estimate.
// No screen-space samples or temporal data enter this lookup.
vec3 geLocalReturn(vec3 cellPosition,vec3 geometric,vec3 normal,bool split)
{
    // Move the interpolation point one occupied cell into the open side.
    // A view-vector offset would move the illumination under camera motion.
    vec3 bias = geometric / float(geFieldGrid.w);
    vec3 p = cellPosition+bias;
    vec3 last = vec3(geFieldGrid.xyz)-1.;
    vec3 span = min(p,last-p);
    float edge = min(span.x,min(span.y,span.z));
    if (edge <= 0.) return vec3(0);
    uvec3 cell = uvec3(min(floor(p),last-1.));
    vec3 f = p-vec3(cell);
    uvec3 nAxis = uvec3(0,2,4)+uvec3(lessThan(normal,vec3(0)));
    vec3 weights = normal*normal;
    vec3 sum = vec3(0);
    vec3 front=vec3(0.),back=vec3(0.);
    bvec3 change=notEqual(lessThan(geometric,vec3(0)),lessThan(normal,vec3(0)));
    vec3 w=geometric*geometric;
    vec3 aWeight=mix(w,vec3(0.),change),bWeight=mix(vec3(0.),w,change);
    float scale = 0.;
    uvec3 tile=cell>>1u;
    uvec3 n=(geFieldGrid.xyz+1u)>>1u;
    uint origin=tile.x+n.x*(tile.y+n.y*tile.z);
    uvec3 parity=cell&1u;
    uint lane=parity.x+2u*parity.y+4u*parity.z;
    for (uint j=0u; j<8u; j+=2u) {
        uvec3 corner=(uvec3(j)>>uvec3(0,1,2))&1u;
        uint index=origin+n.x*(parity.y*corner.y+n.y*parity.z*corner.z);
        uint a=geFieldWords[index], b=geFieldWords[index+parity.x];
        geLocalCorner(a==0u?0u:a+18u*(lane^j),corner,f,bias,normal,nAxis,weights,split,aWeight,bWeight,sum,scale,front,back);
        geLocalCorner(b==0u?0u:b+18u*(lane^j^1u),corner+uvec3(1,0,0),f,bias,normal,nAxis,weights,split,aWeight,bWeight,sum,scale,front,back);
    }
    if(split){
        // The tilted cosine integrates to k on the geometric front and
        // 1-k behind it. Estimate those two radiances independently in
        // the same six-axis basis. The ratio clips the mapped response
        // to the incident side, including at an unlit thin sheet.
        float k=clamp(.5+.5*dot(normal,geometric),0.,1.);
        front*=k;
        back*=1.-k;
        sum*=front/max(front+back,vec3(1.e-30));
    }
    return sum * (smoothstep(0.,1.,edge)/max(.005,scale));
}
