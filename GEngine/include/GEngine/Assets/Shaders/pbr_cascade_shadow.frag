#version 450 core
#ifndef GENGINE_MESH_COMPUTE
//out vec4 FragColor;

layout(location = 0) out vec4 FragColor;
uniform bool geLinearHdr = false;
// Entity IDs belong to the dedicated integer picking pass.

in VS_OUT {
    vec3 FragPos;
    vec3 Normal;
    vec2 TexCoords;
#ifdef GENGINE_TYPED_MATERIAL
    vec3 LocalPosition;
    vec3 LocalNormal;
    mat3 NormalMatrix;
#endif
#ifdef GENGINE_EXTENDED_PBR
    vec3 WorldTangent;
    vec3 WorldBitangent;
#endif
} fs_in;

uniform sampler2D albedoMap;
uniform sampler2D normalMap;
uniform sampler2D metallicMap;
uniform sampler2D roughnessMap;
uniform sampler2D aoMap;

uniform sampler2D diffuseTexture;
uniform sampler2DArray shadowMap;
uniform samplerCube pointShadowDepthMap;

uniform vec3 lightDir;

uniform vec3 lightPos; // position of the light source
uniform vec3 viewPos;
uniform float farPlane;

uniform vec3 pointlightColor;
uniform vec3 directionallightColor;

// Unpacked callers can still supply the original single-light uniforms.
uniform bool frameLights;
uniform bool frameDirectional;
uniform bool framePoint;
uniform bool frameDirectionalShadows;
uniform bool framePointShadows;
// Default-off for legacy callers; the frame adapter supplies validated typed data.
uniform bool frameSpot;
uniform bool frameSpotShadows;
uniform sampler2D spotShadowMap;
#ifdef GENGINE_VIEW_LIGHTS
layout(binding=12) uniform sampler2DArray geSunPages[2];
layout(binding=14) uniform sampler2DArray geSpotPages[3];
#endif
uniform mat4 spotLightSpaceMatrix;
uniform float spotShadowBias;
uniform int spotPcfRadius;
float SpotVisibility(vec3 world)
{
    if(!frameSpotShadows)return 1.0;
    vec4 clip=spotLightSpaceMatrix*vec4(world,1.0);
    if(clip.w<=0.0)return 1.0;
    vec3 p=clip.xyz/clip.w*.5+.5;
    if(any(lessThan(p,vec3(0))) || any(greaterThan(p,vec3(1))))return 1.0;
#ifdef PROFILE_SHADOW_RECEIVER
    vec2 texel=vec2(geSpotOwners[0].projection.w);
#else
    vec2 texel=1.0/vec2(textureSize(spotShadowMap,0));
#ifdef GENGINE_VIEW_LIGHTS
    bool ownedProfile=geSplits[4].w>0.;
    if(ownedProfile)texel=vec2(geSpotOwners[0].projection.w);
#endif
#endif
    float visible=0.0;
    int radius=clamp(spotPcfRadius,0,2);
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x) {
        vec2 uv=p.xy+vec2(x,y)*texel;
        // Samples outside the cone are unoccluded; never repeat a depth edge.
        if(any(lessThan(uv,vec2(0))) || any(greaterThan(uv,vec2(1))))visible+=1.;
        else{
#ifdef PROFILE_SHADOW_RECEIVER
            float z=textureLod(geSpotPages[0],vec3(uv,float(geSpotOwners[0].page.y)),0.).r;
#elif defined(GENGINE_VIEW_LIGHTS)
            float z=ownedProfile?textureLod(geSpotPages[0],vec3(uv,float(geSpotOwners[0].page.y)),0.).r:
                                 texture(spotShadowMap,uv).r;
#else
            float z=texture(spotShadowMap,uv).r;
#endif
            visible+=step(p.z-spotShadowBias,z);
        }
    }
    return visible/float((radius*2+1)*(radius*2+1));
}
uniform vec3 spotPosition;
uniform vec3 spotDirection;
uniform vec3 spotColor;
uniform float spotRange;
uniform float spotInnerCos;
uniform float spotOuterCos;

uniform float pointShadowfarPlane;
uniform bool shadows;


uniform vec3 metalness;
// Authored material factor; color-space conversion never controls roughness.
uniform float roughnessScale = 1.0;
#ifdef GENGINE_TYPED_MATERIAL
uniform vec4 baseColor;
uniform float metallicFactor;
uniform float normalStrength;
uniform int normalConvention;
uniform float aoStrength;
uniform vec3 emissive;
#ifdef GENGINE_EXTENDED_PBR
uniform sampler2D emissiveMap;
uniform uint materialChannels;
#define SCALAR_CHANNEL(shift) ((materialChannels >> shift) & 3u)
#else
#define SCALAR_CHANNEL(shift) 0
#endif
#endif

#endif

const float PI = 3.14159265359;

vec3 unitOr(vec3 v, vec3 fallback)
{
    float squared = dot(v, v);
    return squared > 1e-24 ? v * inversesqrt(squared) : fallback;
}

#ifndef GENGINE_MESH_COMPUTE
// A sample-frequency invocation does not require ordinary interpolants
// to be at the sample. Match the material and basis to the surface address.
#ifdef GENGINE_MESH_LIGHTS
#define GE_SURFACE_INPUT(varyingValue) interpolateAtSample(varyingValue,gl_SampleID)
#else
#define GE_SURFACE_INPUT(varyingValue) (varyingValue)
#endif

#ifdef GENGINE_MESH_LIGHTS
float meFilterRoughness(float roughness,vec3 smoothN) {
    // Projected-space geometric GGX filtering. Use the maximum eigenvalue
    // of the smooth-normal covariance over one MSAA stratum. Texture
    // normals retain their own anisotropically filtered detail.
    vec3 nx=dFdx(smoothN),ny=dFdy(smoothN);
    float xx=dot(nx,nx),xy=dot(nx,ny),yy=dot(ny,ny);
    float width=xx+yy+sqrt((xx-yy)*(xx-yy)+4.*xy*xy);
    // Twice the largest eigenvalue with box variance 1/(12 * samples).
    float kernel=width/(12.*float(max(1,gl_NumSamples)));
    float alpha=clamp(roughness,0.,1.);
    alpha*=alpha;
    return sqrt(sqrt(min(1.,alpha*alpha+min(.18,kernel))));
}

vec3 meValidNormal(vec3 N,vec3 V,vec3 g) {
    // When a smooth normal sends the reflected ray below the surface,
    // find the shortest correction towards the face in that normal plane.
    // Solve reflect(-V, normalize(N+t*g)).g = z. Keep the grazing limit
    // used by Cycles, including at nearly tangent view angles.
    float faceView=clamp(dot(V,g),0.,1.);
    float faceNormal=dot(N,g),nv=dot(N,V);
    float z=min(.9*faceView,.01);
    float gap=faceView+z-2.*nv*faceNormal;
    if(faceNormal<=0. || faceView<=0.)N=g;
    else if(gap>0.){
        float a=faceView-z,b=nv-z*faceNormal;
        float d=sqrt(b*b+a*gap);
        float t=b<0. ? (d-b)/max(a,1.e-12) : gap/max(b+d,1.e-12);
        N=unitOr(N+t*g,g);
    }
    return N;
}
#endif

vec3 getNormalFromMap(vec2 uvs,vec3 encoded)
{
    vec3 tangentNormal = encoded * 2.0 - 1.0;
#ifdef GENGINE_SHARED_OPAQUE_MATERIAL
    // Called only for a bound normal map. The original basic declaration used
    // a derivative basis, a negative bitangent and the authored green sign.
    if ((materialChannels & 127u) == 0u && (frameTextureMask & 32u) == 0u && normalConvention == 0) {
        vec3 n = unitOr(GE_SURFACE_INPUT(fs_in.Normal), vec3(0, 1, 0));
        vec3 t = unitOr(dFdx(fs_in.FragPos) * dFdy(uvs).t - dFdy(fs_in.FragPos) * dFdx(uvs).t, vec3(0));
        vec3 b = -unitOr(cross(n, t), vec3(0));
        tangentNormal.xy *= normalStrength;
        return dot(b, b) == 0.0 ? n : unitOr(mat3(t, b, n) * tangentNormal, n);
    }
#endif
#ifdef GENGINE_EXTENDED_PBR
    tangentNormal.xy *= vec2(normalStrength, normalConvention == 0 ? -normalStrength : normalStrength);
#elif defined(GENGINE_TYPED_MATERIAL)
    tangentNormal.xy *= vec2(normalStrength, normalConvention == 0 ? normalStrength : -normalStrength);
#endif
    vec3 Q1 = dFdx(fs_in.FragPos);
    vec3 Q2 = dFdy(fs_in.FragPos);
    vec2 st1 = dFdx(uvs);
    vec2 st2 = dFdy(uvs);

    // Preserve the existing material bitangent convention.
    vec3 N = unitOr(GE_SURFACE_INPUT(fs_in.Normal), vec3(0, 1, 0));
#ifdef GENGINE_EXTENDED_PBR
    float determinant = st1.s*st2.t - st1.t*st2.s;
    vec3 dPdu = (Q1*st2.t - Q2*st1.t) * sign(determinant);
    vec3 dPdv = (Q2*st1.s - Q1*st2.s) * sign(determinant);
    if ((frameTextureMask & 64u) != 0u) {
        dPdu=GE_SURFACE_INPUT(fs_in.WorldTangent);
        dPdv=GE_SURFACE_INPUT(fs_in.WorldBitangent);
    }
    dPdu -= N * dot(N, dPdu);
    if (dot(dPdu, dPdu) <= 1e-24) return N;
    vec3 T = normalize(dPdu);
    vec3 B = cross(N, T) * (dot(cross(N, T), dPdv) < 0.0 ? -1.0 : 1.0);
#else
    vec3 T = unitOr(Q1*st2.t - Q2*st1.t, vec3(0));
    vec3 B = -unitOr(cross(N, T), vec3(0));
    if (dot(B, B) == 0.0) return N;
#endif
    mat3 TBN = mat3(T, B, N);

    return unitOr(TBN * tangentNormal, N);
}

// Material terms are shared by every light on this fragment. Smith G1 cancels
// N.V and N.L in the microfacet denominator before either can approach zero.
struct DirectSurface {
    vec3 N, V, F0, diffuse;
#ifdef GENGINE_CORRELATED_DIRECT
    float alphaSquared, ndotV, smithViewRoot;
#else
    float alphaSquared, smithK, viewVisibility;
#endif
};

DirectSurface directSurface(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness)
{
    float r = clamp(roughness, 0.045, 1.0);
    float alpha = r * r;
    float k = (r + 1.0) * (r + 1.0) * 0.125;
    float nv = max(dot(N, V), 0.0);
#ifdef GENGINE_CORRELATED_DIRECT
    float a2=alpha*alpha;
    return DirectSurface(N,V,mix(metalness,albedo,metallic),(1.0-metallic)*albedo/PI,
                         a2,nv,sqrt(a2+(1.0-a2)*nv*nv));
#else
    return DirectSurface(N, V, mix(metalness, albedo, metallic), (1.0 - metallic) * albedo / PI,
        alpha * alpha, k, nv > 0.0 ? 0.25 / (nv * (1.0 - k) + k) : 0.0);
#endif
}

#ifdef GENGINE_VIEW_LIGHTS
layout(binding = 19) uniform samplerCube geIrradiance;
layout(binding = 20) uniform samplerCube gePrefiltered;
layout(binding = 21) uniform sampler2D geBrdfLut;
#ifdef GENGINE_IRRADIANCE_FIELD
layout(std430,binding=6) readonly buffer GEngineIrradianceField {
    uvec4 geFieldGrid;
    vec4 geFieldWorld; // Origin and lookup cell width in native metres.
    vec4 geFieldLimits;
    uint geFieldWords[];
};
uniform bool geShowUnsupported;
bool geFieldSupported = false;

vec3 fieldSample(uint address, float basis[9])
{
    vec3 value = vec3(0);
    for (int i=0;i<4;++i) {
        vec2 a=unpackHalf2x16(geFieldWords[address+3u*uint(i)]);
        vec2 b=unpackHalf2x16(geFieldWords[address+3u*uint(i)+1u]);
        vec2 c=unpackHalf2x16(geFieldWords[address+3u*uint(i)+2u]);
        value += vec3(a,b.x)*basis[2*i] + vec3(b.y,c)*basis[2*i+1];
    }
    return value + vec3(unpackHalf2x16(geFieldWords[address+12u]),
                       unpackHalf2x16(geFieldWords[address+13u]).x)*basis[8];
}

vec3 fieldIrradiance(vec3 shadingNormal)
{
    vec3 p=fs_in.FragPos;
    // Screen derivatives give the geometric side visible to this camera,
    // including the back side of a two-sided sheet and mirrored instances.
    vec3 normal=unitOr(cross(dFdx(p),dFdy(p)),unitOr(fs_in.Normal,vec3(0,1,0)));
    vec3 n=dot(shadingNormal,normal)<0.0 ? -shadingNormal : shadingNormal;
    float basis[9]=float[9](.28209479,.48860251*n.y,.48860251*n.z,.48860251*n.x,
        1.09254843*n.x*n.y,1.09254843*n.y*n.z,.31539157*(3.0*n.z*n.z-1.0),
        1.09254843*n.x*n.z,.54627422*(n.x*n.x-n.y*n.y));
#ifdef GENGINE_CELL_IRRADIANCE
    float tolerance=geFieldLimits.x;
    vec3 grid=(p+normal*tolerance-geFieldWorld.xyz)/geFieldWorld.w;
    if(any(lessThan(grid,vec3(0))) || any(greaterThanEqual(grid,vec3(geFieldGrid.xyz))))return vec3(0);
    uvec3 c=uvec3(grid);
    uint token=geFieldWords[c.x+geFieldGrid.x*(c.y+geFieldGrid.y*c.z)];
    uint nodes=geFieldGrid.x*geFieldGrid.y*geFieldGrid.z;
    vec3 local=fract(grid);
    // At most two spatial subdivisions and six actual geometry planes.
    for(int depth=0;depth<8 && token>=0x40000000u && token!=0xffffffffu;++depth){
        uint address=nodes+(token&0x3fffffffu);
        if((token>>30)==1u){
            uvec3 halfCell=uvec3(greaterThanEqual(local,vec3(.5)));
            local=2.0*local-vec3(halfCell);
            token=geFieldWords[address+halfCell.x+2u*halfCell.y+4u*halfCell.z];
        }else{
            bool pooled=(token>>30)==3u;
            uint at=pooled ? nodes+geFieldWords[address] : address;
            vec4 plane=uintBitsToFloat(uvec4(geFieldWords[at],geFieldWords[at+1u],
                geFieldWords[at+2u],geFieldWords[at+3u]));
            float d=dot(plane.xyz,p)-plane.w;
            bool positive=abs(d)<=tolerance ? dot(normal,plane.xyz)>=0.0 : d>0.0;
            token=geFieldWords[address+(pooled?1u:4u)+uint(positive)];
        }
    }
    geFieldSupported=token<geFieldGrid.w;
    if(!geFieldSupported)return vec3(0);
    uint lighting=floatBitsToUint(geFieldLimits.z);
    if(floatBitsToUint(geFieldLimits.w)==5u){
        uint direct=geFieldWords[lighting],sourceCount=geFieldWords[lighting+1u];
        lighting+=3u;
        if(token>=direct){
            uint pair=geFieldWords[lighting+14u*(direct+sourceCount)+token-direct];
            uint base=lighting+14u*direct;
            return max(vec3(0),mix(fieldSample(base+14u*(pair&4095u),basis),
                fieldSample(base+14u*((pair>>12)&4095u),basis),float(pair>>24)/16.0));
        }
    }
    return max(vec3(0),fieldSample(lighting+14u*token,basis));
#else
    vec3 location=floor((p-geFieldWorld.xyz)/geFieldWorld.w);
    if(any(lessThan(location,vec3(0))) || any(greaterThanEqual(location,vec3(geFieldGrid.xyz))))return vec3(0);
    uvec3 c=uvec3(location);
    uint cell=6u*(c.x+geFieldGrid.x*(c.y+geFieldGrid.y*c.z));
    uint first=6u*geFieldGrid.x*geFieldGrid.y*geFieldGrid.z;
    float epsilon=geFieldLimits.x, total=0.0;
    vec3 sum=vec3(0);
    int accepted=0;
    for(int group=0;group<2;++group){
        int begin=group==0 ? 0 : 8, end=group==0 ? 8 : 12;
        for(int slot=begin;slot<end;++slot){
            uint pair=geFieldWords[cell+uint(slot/2)];
            uint index=(pair >> (16u*uint(slot%2))) & 65535u;
            if(index==65535u)break;
            uint record=first+1554u*index;
            vec3 probe=uintBitsToFloat(uvec3(geFieldWords[record],geFieldWords[record+1u],geFieldWords[record+2u]));
            vec3 v=p-probe;
            float facing=-dot(v,normal);
            if(facing<0.0)continue;
            v+=normal*(8.0*epsilon);
            float radius=uintBitsToFloat(geFieldWords[record+3u]);
            float r2=radius*radius,d2=dot(v,v);
            if(d2>=r2)continue;
            vec3 av=abs(v);
            int axis=(av.x>=av.y && av.x>=av.z)?0:(av.y>=av.z?1:2);
            float depth=av[axis];
            vec2 uv=vec2(v[(axis+1)%3],v[(axis+2)%3])/max(depth,1e-12);
            uvec2 tile=uvec2(clamp(floor((uv+1.0)*4.0),vec2(0),vec2(7)));
            uint face=2u*uint(axis)+uint(v[axis]<0.0);
            uint a=record+18u+4u*((face*8u+tile.y)*8u+tile.x);
            vec4 plane=uintBitsToFloat(uvec4(geFieldWords[a],geFieldWords[a+1u],geFieldWords[a+2u],geFieldWords[a+3u]));
            if(depth>plane.w || dot(plane.xyz,v)>1.0)continue;
            d2=max(d2,epsilon*epsilon);
            float weight=(.1+.9*min(1.0,4.0*facing*inversesqrt(d2)))*min(1.0,4.0*(1.0-d2/r2))/d2;
            sum+=weight*fieldSample(record+4u,basis);
            total+=weight;
            if(++accepted==4)break;
        }
        if(total>0.0)break;
    }
    geFieldSupported=total>0.0;
    return geFieldSupported ? max(sum/total,vec3(0)) : vec3(0);
#endif
}
#endif
#ifdef GENGINE_LOCAL_PROBE
layout(binding = 22) uniform samplerCube geLocalIrradiance;
uniform float geFallbackSkyScale = 1.0;
layout(binding = 23) uniform samplerCube geLocalPrefiltered;
uniform vec4 geLocalOrigin; // World capture origin and independent radiance scale.
uniform vec4 geLocalMinimum; // Minimum world corner and blend distance.
uniform vec4 geLocalMaximum; // Maximum world corner and last roughness mip.
uniform ivec3 geLocalModes; // Local specular, local diffuse, box projection.
uniform float geSecondaryBlend; // Zero when the second diffuse sample is unavailable.
uniform vec3 geSecondaryMinimum, geSecondaryMaximum;
uniform vec4 geSecondaryOrigin; // World origin and uncompressed capture gain.
uniform vec3 geSecondarySH[9];
uniform float geRoomBlend;
uniform vec3 geRoomMinimum, geRoomMaximum, geRoomOrigin;
uniform vec3 geRoomSH[9]; // Absolute scene-linear E/pi in this compartment.

float sampleFacing(vec3 origin)
{
    // Reject the reverse side of a thin wall. Use its geometric normal so
    // normal-map details cannot punch holes into a diffuse sample's coverage.
    return smoothstep(0.0, 0.08, dot(unitOr(fs_in.Normal, vec3(0,1,0)), origin - fs_in.FragPos));
}

float diffuseSampleWeight(vec3 origin, vec3 boxMin, vec3 boxMax, float blend)
{
    vec3 edge = min(fs_in.FragPos - boxMin, boxMax - fs_in.FragPos);
    return smoothstep(0.0, blend, min(edge.x, min(edge.y, edge.z))) * sampleFacing(origin);
}

vec3 bakedIrradiance(vec3 n, vec3 sh[9])
{
    // Cosine-band factors already belong to the stored E/pi coefficients.
    vec3 e = 0.28209479 * sh[0]
           + 0.48860251 * (n.y * sh[1] + n.z * sh[2] + n.x * sh[3])
           + 1.09254843 * (n.x*n.y * sh[4] + n.y*n.z * sh[5] + n.x*n.z * sh[7])
           + 0.31539157 * (3.0*n.z*n.z - 1.0) * sh[6]
           + 0.54627422 * (n.x*n.x - n.y*n.y) * sh[8];
    return max(e, vec3(0));
}

vec3 probeReflectionDirection(vec3 position, vec3 ray)
{
    if (geLocalModes.z == 0) return ray;
    vec3 corner = mix(geLocalMinimum.xyz, geLocalMaximum.xyz, greaterThan(ray, vec3(0)));
    bvec3 parallel = equal(ray, vec3(0));
    vec3 distances = (corner - position) / mix(ray, vec3(1), parallel);
    distances = mix(distances, vec3(1e30), parallel);
    float exitDistance = min(distances.x, min(distances.y, distances.z));
    vec3 fromCapture = position - geLocalOrigin.xyz + ray * exitDistance;
    return dot(fromCapture, fromCapture) > 1e-10 ? fromCapture : ray;
}
#endif

#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
layout(binding=25) uniform sampler2DArray geDirectionalLightmap;
layout(std430,binding=7) readonly buffer GEngineLightmapUV { uint geLightmapWords[]; };
uniform uint geLightmapFirst, geLightmapCharts;

vec2 chartPlane(vec3 position, uint axis)
{
    return axis==0u ? position.yz : axis==1u ? position.xz : position.xy;
}

#ifdef GENGINE_SPATIAL_LIGHTMAP
// The spare lane of the lower texel describes a solid cut across the
// four real sites. Keep a bilinear sample when they agree. At a cut use
// the nearest full edge or corner belonging to the receiver's side.
vec2 supportedTexel(vec2 texel,vec2 size)
{
    vec2 base=clamp(floor(texel-.5),vec2(0.),size-1.);
    float plane=texelFetch(geDirectionalLightmap,ivec3(ivec2(base),2),0).w;
    if(plane==0.)return texel;
    uint code=(packHalf2x16(vec2(plane,0.))&32767u)-1024u;
    vec2 f=clamp(texel-.5-base,0.,1.);
    // The remaining normal half values hold two six-bit boundaries.
    // When two solids cross, each quadrant has its own sample.
    if(code>=28672u){
        if(code>=30720u)return texel;
        uint cuts=(code-28672u)|(plane<0. ? 2048u : 0u);
        return base+.5+step(vec2(cuts&63u,cuts>>6u)/63.,f);
    }
    vec2 n;
    float distance;
    if(plane<0.){
        n=(code&1024u)==0u ? vec2(1.,0.) : vec2(0.,1.);
        distance=float(code&1023u)/1023.-.5;
    }else{
        float angle=float((code>>6u)&31u)*(3.14159265359/32.);
        n=vec2(cos(angle),sin(angle));
        distance=(float(code&63u)/63.-.5)*(abs(n.x)+abs(n.y));
    }
    uint side=1u+(code>>11u);
    if(dot(n,f-.5)<distance)side=15u-side;
    if(side==9u)f=vec2(f.x+f.y>1. ? 1. : 0.);
    else if(side==6u)f=f.x>f.y ? vec2(1.,0.) : vec2(0.,1.);
    else if(bitCount(side)==3){
        vec2 corner=vec2((side&10u)==10u ? 1. : 0.,(side&12u)==12u ? 1. : 0.);
        if(abs(corner.x-f.x)<abs(corner.y-f.y))f.x=corner.x;
        else f.y=corner.y;
    }else{
        if((side&5u)==0u)f.x=1.;
        if((side&10u)==0u)f.x=0.;
        if((side&3u)==0u)f.y=1.;
        if((side&12u)==0u)f.y=0.;
    }
    return base+.5+f;
}
#endif

#if defined(GENGINE_SPATIAL_LIGHTMAP) && defined(GENGINE_REFLECTION_VISIBILITY)
// Refine only the existing exterior visibility test. No radiance lookup
// changes, no new provider, and no reflected light from a finite hit.
float geChartExterior=-1.;
float maskBit(uint record,uint bit)
{
    return float((geLightmapWords[record+(bit>>5u)]>>(bit&31u))&1u);
}

float directionVisibility(uint address,uint bit,vec2 weight)
{
    uint record=geLightmapCharts+geLightmapWords[address];
    return mix(mix(maskBit(record,bit),maskBit(record,bit+1u),weight.x),
               mix(maskBit(record,bit+64u),maskBit(record,bit+65u),weight.x),weight.y);
}

float chartExterior(uint tag,vec2 texel,vec3 direction)
{
    uint axis=tag&3u;
    if(direction[axis]*((tag&4u)==0u ? 1. : -1.)<=0.)return 0.;
    uint record=geLightmapCharts+(tag>>4u);
    uint origin=geLightmapWords[record], dimensions=geLightmapWords[record+1u];
    uvec2 size=uvec2(dimensions&65535u,dimensions>>16u);
    vec2 grid=clamp(texel-.5-vec2(origin&65535u,origin>>16u),vec2(0.),vec2(size-1u));
    uvec2 pixel=uvec2(grid);
    vec2 f=fract(grid);
    vec2 slope=vec2(direction[(axis+1u)%3u],direction[(axis+2u)%3u])/dot(abs(direction),vec3(1.));
    vec2 p=clamp(.5+.5*vec2(slope.x+slope.y,slope.x-slope.y),0.,1.)*vec2(63,31);
    uvec2 first=min(uvec2(p),uvec2(62,30));
    uint bit=first.x+first.y*64u;
    vec2 g=p-vec2(first);
    uint block=record+3u+pixel.x+pixel.y*size.x;
    uint dx=pixel.x+1u<size.x ? 1u : 0u;
    uint dy=pixel.y+1u<size.y ? size.x : 0u;
    return mix(mix(directionVisibility(block,bit,g),directionVisibility(block+dx,bit,g),f.x),
               mix(directionVisibility(block+dy,bit,g),directionVisibility(block+dx+dy,bit,g),f.x),f.y);
}
#endif

#ifdef GENGINE_SPATIAL_LIGHTMAP
// The directional terms and the luminance of the RGB term form one SH9
// irradiance field. The chromaticity is anchored at the site's normal.
float surfaceLuminance(vec3 n,float dc,vec3 first,vec4 b,vec4 c)
{
    float y=0.28209479*dc + 0.48860251*dot(n.yzx,first)
           + 1.09254843*dot(n.xyx*n.yzz,vec3(b.zw,c.y))
           + 0.31539157*(3.*n.z*n.z-1.)*c.x
           + 0.54627422*(n.x*n.x-n.y*n.y)*c.z;
    return max(y,0.);
}
#endif

#ifdef GENGINE_SURFACE_LIGHTING
bool baseLightmap(bool onlyVisibility,vec3 surfaceDx,vec3 surfaceDy,vec3 n, out vec3 irradiance, out float fallbackWeight,
#else
bool lightmapIrradiance(vec3 n, out vec3 irradiance, out float fallbackWeight,
#endif
                        vec3 reflectedAxis, bool needsBroad, out vec3 broadRadiance)
{
    // The bake stores a second, affine UV set per chart. Derivatives come
    // from world position so adjacent charts never introduce an atlas-sized LOD.
#ifdef GENGINE_SURFACE_LIGHTING
    vec3 p=fs_in.FragPos, dx=surfaceDx, dy=surfaceDy;
#else
    vec3 p=fs_in.FragPos, dx=dFdx(p), dy=dFdy(p);
#endif
    uint tri=geLightmapFirst+uint(gl_PrimitiveID);
#ifdef GENGINE_SPATIAL_LIGHTMAP
    uint block=3u*(tri>>4u);
    uint lane=2u*(tri&15u)+(gl_FrontFacing ? 0u : 1u);
    uint bit=1u<<lane;
    if((geLightmapWords[block]&bit)==0u)return false;
    uint starts=geLightmapWords[block+1u];
    uint rank=uint(bitCount(starts&(bit|(bit-1u))));
    uint chart=geLightmapWords[geLightmapWords[block+2u]+rank-1u];
    vec2 size=vec2(textureSize(geDirectionalLightmap,0).xy);
    vec2 texel,du=vec2(0.),dv=vec2(0.);
    if((chart>>31u)!=0u){
        texel=vec2(chart&4095u,(chart>>12u)&4095u)+.5;
    }else{
        uint row=geLightmapCharts+4u*(chart-1u);
        uint tag=geLightmapWords[row], axis=tag&3u;
        float density=uintBitsToFloat(geLightmapWords[row+1u]);
        vec2 bias=uintBitsToFloat(uvec2(geLightmapWords[row+2u],geLightmapWords[row+3u]));
#ifdef GENGINE_SURFACE_LIGHTING
        texel=chartPlane(interpolateAtSample(fs_in.FragPos,gl_SampleID),axis)*abs(density)+bias;
#else
        texel=chartPlane(interpolateAtCentroid(fs_in.FragPos),axis)*abs(density)+bias;
#endif
        if(density>0.){
            du=chartPlane(dx,axis)*density/size;
            dv=chartPlane(dy,axis)*density/size;
        }else if(tag>=8u)texel=supportedTexel(texel,size);
#ifdef GENGINE_REFLECTION_VISIBILITY
        if((tag&8u)!=0u && !needsBroad)
            geChartExterior=chartExterior(tag,texel,reflectedAxis);
#endif
    }
#ifdef GENGINE_SURFACE_LIGHTING
    if(onlyVisibility)return false;
#endif
    vec2 uv=texel/size;
    vec4 a=textureGrad(geDirectionalLightmap,vec3(uv,0.),du,dv);
    vec4 b=textureGrad(geDirectionalLightmap,vec3(uv,1.),du,dv);
    vec4 c=textureGrad(geDirectionalLightmap,vec3(uv,2.),du,dv);
    float dc=dot(a.rgb,vec3(.2126,.7152,.0722));
    vec3 tint=a.rgb/max(dc,1.e-8);
    vec3 first=vec3(a.w,b.xy);
    vec3 normal=dot(cross(dx,dy),fs_in.Normal)<0. ? -n : n;
    irradiance=tint*surfaceLuminance(normal,dc,first,b,c);
    broadRadiance=needsBroad ? tint*surfaceLuminance(reflectedAxis,dc,first,b,c) : vec3(0.);
    fallbackWeight=0.;
#else
#ifdef GENGINE_SURFACE_LIGHTING
    if(onlyVisibility)return false;
#endif
#ifdef GENGINE_SPARSE_LIGHTMAP
    uint lane=2u*(tri&15u)+(gl_FrontFacing ? 0u : 1u);
    uint mask=geLightmapWords[2u*(tri>>4u)];
    uint bit=1u<<lane;
    if((mask&bit)==0u)return false;
    uint index=geLightmapWords[2u*(tri>>4u)+1u]+uint(bitCount(mask&(bit-1u)));
    uint chart=geLightmapWords[index];
#else
    // GELM0001 uses two words. GELM0002 uses an odd transform offset.
    bool pairs=(geLightmapCharts&1u)!=0u;
    uint side=gl_FrontFacing ? 0u : 1u;
    uint word=geLightmapWords[pairs ? tri : 2u*tri+side];
    uint chart=pairs ? ((word>>(16u*side))&65535u) : word;
    if(chart==0u)return false;
#endif
    uint row=geLightmapCharts+4u*(chart-1u);
    uint axis=geLightmapWords[row];
#ifdef GENGINE_LIGHTMAP_CELLS
    bool discrete=(axis&4u)!=0u;
    axis&=3u;
#endif
    float density=uintBitsToFloat(geLightmapWords[row+1u]);
    vec2 bias=uintBitsToFloat(uvec2(geLightmapWords[row+2u],geLightmapWords[row+3u]));
    vec2 size=vec2(textureSize(geDirectionalLightmap,0).xy);
    // The pixel centre can fall outside a thin triangle. Keep the lookup
    // on its sheet, with the original plane derivatives for the mip footprint.
#ifdef GENGINE_SURFACE_LIGHTING
    vec2 uv=(chartPlane(interpolateAtSample(fs_in.FragPos,gl_SampleID),axis)*density+bias)/size;
#else
    vec2 uv=(chartPlane(interpolateAtCentroid(fs_in.FragPos),axis)*density+bias)/size;
#endif
    vec2 du=chartPlane(dx,axis)*density/size, dv=chartPlane(dy,axis)*density/size;
#ifdef GENGINE_LIGHTMAP_CELLS
    // Cells on intersected sheets only certify their own support. Point
    // sample the resident base level without a gather or cross-cell mips.
    vec2 subcell=uv*size;
    if(discrete){
        uv=(floor(uv*size)+.5)/size;
        du=dv=vec2(0.);
    }
#endif
    vec4 v[7];
    for(int i=0;i<7;++i)
        v[i]=textureGrad(geDirectionalLightmap,vec3(uv,float(i)),du,dv);
#ifdef GENGINE_LIGHTMAP_CELLS
    if(discrete && v[6].w<0.){
        // Discontinuous charts never fade. -1 means no valid footprint.
        // Otherwise the spare half carries the exact -(1 + nine-bit mask).
        uvec2 cell=uvec2(fract(subcell)*3.);
        uint bitIndex=cell.x+3u*cell.y;
        if((uint(-v[6].w-1.) & (1u<<bitIndex))==0u)return false;
    }
#endif
    vec3 sh[9]=vec3[9](v[0].xyz,vec3(v[0].w,v[1].xy),vec3(v[1].zw,v[2].x),v[2].yzw,
                         v[3].xyz,vec3(v[3].w,v[4].xy),vec3(v[4].zw,v[5].x),v[5].yzw,v[6].xyz);
    // Preserve the authored tangent basis and normal texture, oriented to the visible side.
    irradiance=bakedIrradiance(dot(cross(dx,dy),fs_in.Normal)<0.0 ? -n : n,sh);
    // The wide cosine prefilter at the reflection vector uses the same
    // incident field, before receiver colour. Both finite hits and openings
    // are in this field. There is no analytic first-hit sun in the atlas.
    broadRadiance=needsBroad ? bakedIrradiance(reflectedAxis,sh) : vec3(0.);
    // The unused half in GELM0001 is zero in older bakes. New charts fade to
    // the actual diffuse provider only along a smooth edge with an uncharted neighbour.
    fallbackWeight=clamp(v[6].w,0.0,1.0);
#endif
    return true;
}

#ifdef GENGINE_SURFACE_LIGHTING
// The side index selects one oriented panel. Each bin holds a short
// list of triangles with a 4x4 rejection mask. Never extrapolate across
// a cut. A miss retains the validated GELM answer for this same sample.
layout(std430,binding=9) readonly buffer SurfaceGeometry { uint geGeometry[]; };
layout(std430,binding=10) readonly buffer SurfaceLight { uint geCoefficients[]; };
// The profile program only sees base-map triangle addresses. The
// complete program handles the separate opaque side domain as well.
#if defined(GENGINE_SURFACE_SOLID) && !defined(PROFILE_SHADOW_RECEIVER)
#define GE_OPAQUE_SIDE
bool sideIrradiance(uint first,vec3 n,out vec3 orientedNormal,out vec3 sh[9]);
#endif
#ifdef GENGINE_SURFACE_REGIONS
layout(std430,binding=11) readonly buffer SurfaceRegions { uint geRegions[]; };
bool packedRegion(uint root,vec3 p,out uvec3 ids){
    uint kind=(root&0x40000000u)!=0u ? 1u:2u;
    uint id=root&0x3fffffffu;
    for(int depth=0;depth<=30;++depth){
        if(kind==0u)return false;
        if(kind==1u){
            ids=uvec3(geRegions[10]+id*6u);
            return true;
        }
        uint at=geRegions[9]+3u*id;
        uint flags=geRegions[at],dest=geRegions[at+2u];
        uint basis=16u+3u*(flags>>5u);
        vec3 dir=uintBitsToFloat(uvec3(geRegions[basis],geRegions[basis+1u],geRegions[basis+2u]));
        float v=dot(p,dir)-uintBitsToFloat(geRegions[at+1u]);
        if((flags&16u)!=0u && abs(v)<.000002*(1.+max(abs(p.x),max(abs(p.y),abs(p.z)))))return false;
        uint a=flags&3u;
        if(v<0.){
            kind=a;
            id=a==1u?dest:id+1u;
        }else{
            kind=(flags>>2u)&3u;
            id=kind==1u?dest+uint(a==1u):(a==2u?dest:id+1u);
        }
    }
    return false;
}
bool findRegion(uint block,uint bit,vec3 p,out uvec3 ids){
    uint mask=geRegions[block];
    if((mask&bit)==0u)return false;
    uint code=geRegions[geRegions[block+1u]+uint(bitCount(mask&(bit-1u)))];
    for(int depth=0;depth<=30;++depth){
        if(code==0u)return false;
        if((code&0x80000000u)!=0u){
            ids=uvec3(geRegions[10]+(code&0x7fffffffu)*geRegions[6]);
            return true;
        }
        uint at=geRegions[9]+6u*((code&0x3fffffffu)-1u);
        vec4 cut=uintBitsToFloat(uvec4(geRegions[at],geRegions[at+1u],geRegions[at+2u],geRegions[at+3u]));
        float v=dot(p,cut.xyz)-cut.w;
        if((code&0x40000000u)!=0u && abs(v)<.000002*(1.+max(abs(p.x),max(abs(p.y),abs(p.z)))))return false;
        code=geRegions[at+(v<0.?4u:5u)];
    }
    return false;
}
#endif
vec3 panelPoint(uint i){
    return uintBitsToFloat(uvec3(geGeometry[i],geGeometry[i+1u],geGeometry[i+2u]));
}
vec2 panelVertex(uint i){
    return uintBitsToFloat(uvec2(geGeometry[i],geGeometry[i+1u]));
}
float panelCross(vec2 a,vec2 b){return a.x*b.y-a.y*b.x;}
struct SurfaceAddress {
    uvec3 ids;
    vec3 weights;
    bool region;
    bool valid;
};
SurfaceAddress geAddress;
bool locateSurface(vec3 p,out uvec3 ids,out vec3 weights,out bool region){
    region=false;
    uint tri=geLightmapFirst+uint(gl_PrimitiveID);
    if(tri>=geGeometry[3])return false;
    uint blk=16u+(tri>>4u)*2u;
    uint bit=1u<<((tri&15u)*2u+(gl_FrontFacing?0u:1u));
    uint mask=geGeometry[blk];
    if((mask&bit)==0u){
        weights=vec3(1,0,0);
#if defined(GENGINE_SURFACE_REGIONS) && !defined(GENGINE_SURFACE_OPPONENT)
        region=true;
        return findRegion(blk,bit,p,ids);
#else
        return false;
#endif
    }
    uint sheet=geGeometry[geGeometry[blk+1u]+uint(bitCount(mask&(bit-1u)))];
#ifdef GENGINE_SURFACE_REGIONS
    if((sheet&0x80000000u)!=0u){
        weights=vec3(1,0,0);
        region=true;
        return packedRegion(sheet,p,ids);
    }
#elif defined(GENGINE_SURFACE_OPPONENT)
    // Balanced uses the matching GELM at an optional region root.
    if((sheet&0x80000000u)!=0u)return false;
#endif
    vec3 d=p-panelPoint(sheet);
    vec3 u=panelPoint(sheet+3u),v=panelPoint(sheet+6u);
    vec2 xy=vec2(dot(d,u),dot(d,v));
    uvec2 dims=uvec2(geGeometry[sheet+9u],geGeometry[sheet+10u]);
    vec2 pos=xy*uintBitsToFloat(geGeometry[sheet+11u]);
    uvec2 cell=uvec2(clamp(floor(pos),vec2(0),vec2(dims-1u)));
    uint gap=geGeometry[11]-geGeometry[10];
    uint bin=geGeometry[sheet+12u]+cell.x+cell.y*dims.x-gap;
    uint stop=geGeometry[bin+1u]-gap;
    uint first=geGeometry[9],baseVertex=geGeometry[sheet+13u],baseFace=geGeometry[sheet+14u]-gap;
    uvec2 fine=uvec2(clamp(floor((pos-vec2(cell))*4.),vec2(0.),vec2(3.)));
    uint begin=geGeometry[bin]-gap;
    uint n=stop-begin;
    if(n==0u)return false;
    // Address the whole-word stride separately so even very large
    // valid bins never need a 64-bit bit address.
    uint subcell=(fine.y*4u+fine.x)&15u;
    uint base=begin+(n>>5u)*subcell;
    uint column=subcell*(n&31u);
    uint cursor=column&~31u;
    uint bits=geGeometry[base+(cursor>>5u)]&(~0u<<(column&31u));
    for(;;){
        while(bits==0u){
            cursor+=32u;
            if(cursor>=column+n)return false;
            bits=geGeometry[base+(cursor>>5u)];
        }
        uint k=cursor+uint(findLSB(bits))-column;
        if(k>=n)return false;
        bits&=bits-1u;
        uint idsWord=geGeometry[begin+((n+k)>>1u)];
        uint index=(idsWord>>(16u*((n+k)&1u)))&65535u;
        uint pair0,pair1;
#ifdef GENGINE_SURFACE_OPPONENT
        {
            uint code=geGeometry[baseFace+index];
            uint lut=geGeometry[10];
            if((code>>29u)<6u){
                int delta=int(geGeometry[lut+1u+((code>>16u)&8191u)]);
                int a=int(code&65535u);
                pair0=uint(a)|(uint(a+bitfieldExtract(delta,0,16))<<16u);
                pair1=uint(a+bitfieldExtract(delta,16,16))|((code>>29u)<<16u);
            }else{
                uint at=lut+1u+geGeometry[lut]+geGeometry[8]+2u*(code&0x1fffffffu);
                pair0=geGeometry[at];
                pair1=geGeometry[at+1u];
            }
        }
#else
        {
            uint at=baseFace+2u*index;
            pair0=geGeometry[at];
            pair1=geGeometry[at+1u];
        }
#endif
        uvec3 i=baseVertex+uvec3(pair0&65535u,pair0>>16u,pair1&65535u);
        const float guards[6]=float[6](0.,.00001,.0001,.001,.01,.05);
        float threshold=guards[pair1>>16u];
        uvec3 dest=first+i*2u;
        vec2 a=panelVertex(dest.x);
        vec2 ab=panelVertex(dest.y)-a;
        vec2 ac=panelVertex(dest.z)-a;
        vec2 ap=xy-a;
        float det=panelCross(ab,ac);
        float b=panelCross(ap,ac);
        float c=panelCross(ab,ap);
        vec3 w=vec3(det-b-c,b,c);
        if(min(min(w.x,w.y),w.z)>=threshold*det && det>0.){
            w=max(w,vec3(0.));
            weights=w/(w.x+w.y+w.z);
            ids=i*geGeometry[6];
            return true;
        }
    }
    return false;
}

vec2 mixSurface(uvec3 i,vec3 w){
    return unpackHalf2x16(geCoefficients[i.x])*w.x+unpackHalf2x16(geCoefficients[i.y])*w.y+unpackHalf2x16(geCoefficients[i.z])*w.z;
}
// A per-site scale is applied before linear interpolation. Keep RGB
// channels independent, including the signed directional coefficients.
vec3 signedRGB(uint packedWord){
    int x=int(packedWord);
    return vec3(bitfieldExtract(x,0,10),bitfieldExtract(x,10,10),bitfieldExtract(x,20,10));
}
vec4 dcScale(uint a,uint b){return vec4(unpackHalf2x16(a),unpackHalf2x16(b));}
// Version 3 preserves FP16 RGB DC. The eight signed directional
// terms carry luma and two independent opponent residuals each. The
// residuals are orthogonal to linear Rec.709 luma before positivity.
struct OpponentBlock { vec3 dc; vec3 y; float chroma; };
OpponentBlock opponentBlock(uint a,uint b){
    vec3 dc=vec3(unpackHalf2x16(a),unpackHalf2x16(b&65535u).x);
    float m=dot(dc,vec3(.2126,.7152,.0722));
    float base=max(m,exp2(-22.));
    vec3 tint=m>0. ? dc/m : vec3(1.);
    vec2 scales=base*exp2((vec2((b>>16u)&255u,b>>24u)-vec2(180.,178.))/vec2(32.,16.));
    return OpponentBlock(dc,tint*(scales.x/127.),scales.y/7.);
}
vec3 opponentAC(OpponentBlock block,uint code){
    int a=int(code);
    vec2 rb=block.chroma*vec2(bitfieldExtract(a,8,4),bitfieldExtract(a,12,4));
    float g=dot(rb,vec2(-.2126,-.0722))/.7152;
    return block.y*float(bitfieldExtract(a,0,8))+vec3(rb.x,g,rb.y);
}
#ifdef GENGINE_SURFACE_REGIONS
void regionLight(uint id,out vec3 sh[9]){
#ifdef GENGINE_SURFACE_OPPONENT
    {
        OpponentBlock block=opponentBlock(geRegions[id],geRegions[id+1u]);
        sh[0]=block.dc;
        for(uint i=0u;i<4u;++i){
            uint codes=geRegions[id+i+2u];
            sh[2u*i+1u]=opponentAC(block,codes);
            sh[2u*i+2u]=opponentAC(block,codes>>16u);
        }
        return;
    }
#else
    if(geRegions[6]==10u){
        vec4 record=dcScale(geRegions[id],geRegions[id+1u]);
        sh[0]=record.rgb;
        for(uint i=1u;i<9u;++i)sh[i]=signedRGB(geRegions[id+i+1u])*(record.w/511.);
    }else{
        vec2 a=unpackHalf2x16(geRegions[id]),b=unpackHalf2x16(geRegions[id+1u]),c=unpackHalf2x16(geRegions[id+2u]);
        vec2 d=unpackHalf2x16(geRegions[id+3u]),e=unpackHalf2x16(geRegions[id+4u]),f=unpackHalf2x16(geRegions[id+5u]);
        sh[0]=vec3(a,b.x);
        vec3 tint=sh[0]/max(1.e-8,dot(sh[0],vec3(.2126,.7152,.0722)));
        sh[1]=tint*b.y;sh[2]=tint*c.x;sh[3]=tint*c.y;
        sh[4]=tint*d.x;sh[5]=tint*d.y;sh[6]=tint*e.x;
        sh[7]=tint*e.y;sh[8]=tint*f.x;
    }
#endif
}
#endif
void panelLight(uvec3 id,vec3 w,out vec3 sh[9]){
#ifdef GENGINE_SURFACE_OPPONENT
    {
        OpponentBlock x=opponentBlock(geCoefficients[id.x],geCoefficients[id.x+1u]);
        OpponentBlock y=opponentBlock(geCoefficients[id.y],geCoefficients[id.y+1u]);
        OpponentBlock z=opponentBlock(geCoefficients[id.z],geCoefficients[id.z+1u]);
        sh[0]=x.dc*w.x+y.dc*w.y+z.dc*w.z;
        for(uint i=0u;i<4u;++i){
            uvec3 t=id+(i+2u);
            uint a=geCoefficients[t.x],b=geCoefficients[t.y],c=geCoefficients[t.z];
            sh[2u*i+1u]=opponentAC(x,a)*w.x+opponentAC(y,b)*w.y+opponentAC(z,c)*w.z;
            sh[2u*i+2u]=opponentAC(x,a>>16u)*w.x+opponentAC(y,b>>16u)*w.y+opponentAC(z,c>>16u)*w.z;
        }
        return;
    }
#else
#ifdef GENGINE_SPATIAL_LIGHTMAP
    // Only a spatial map may carry regions. The reader requires full
    // 14-word coefficients for all other version-two surfaces.
    if(geGeometry[6]==10u){
        vec4 x=dcScale(geCoefficients[id.x],geCoefficients[id.x+1u]);
        vec4 y=dcScale(geCoefficients[id.y],geCoefficients[id.y+1u]);
        vec4 z=dcScale(geCoefficients[id.z],geCoefficients[id.z+1u]);
        sh[0]=x.rgb*w.x+y.rgb*w.y+z.rgb*w.z;
        vec3 weighted=vec3(x.w,y.w,z.w)*w/511.;
        for(uint i=1u;i<9u;++i){
            uvec3 t=id+(i+1u);
            sh[i]=signedRGB(geCoefficients[t.x])*weighted.x+signedRGB(geCoefficients[t.y])*weighted.y+signedRGB(geCoefficients[t.z])*weighted.z;
        }
        return;
    }
#endif
    for(uint j=0u;j<4u;++j){
        vec2 a=mixSurface(id+3u*j,w),b=mixSurface(id+3u*j+1u,w),c=mixSurface(id+3u*j+2u,w);
        sh[2u*j]=vec3(a,b.x);
        sh[2u*j+1u]=vec3(b.y,c);
    }
    sh[8]=vec3(mixSurface(id+12u,w),mixSurface(id+13u,w).x);
#endif
}

bool lightmapIrradiance(vec3 n, out vec3 irradiance, out float fallbackWeight,
                        vec3 reflectedAxis, bool needsBroad, out vec3 broadRadiance)
{
    vec3 sdx=dFdx(fs_in.FragPos),sdy=dFdy(fs_in.FragPos),g=cross(sdx,sdy);
    vec3 w,sh[9];
    uvec3 ids;
    bool region;
#ifdef GE_OPAQUE_SIDE
    // Independent opaque primitives have no valid GELM offset, even on a
    // miss. Return to the material's original provider without an atlas read.
    if(geLightmapFirst>=0x40000000u){
        vec3 oriented;
        fallbackWeight=0.;
        broadRadiance=vec3(0.);
        if(!sideIrradiance(geLightmapFirst-0x40000000u+1u,n,oriented,sh))return false;
        irradiance=bakedIrradiance(oriented,sh);
        if(needsBroad)broadRadiance=bakedIrradiance(reflectedAxis,sh);
        return true;
    }
#endif
    bool hit=geAddress.valid;
    if(hit){
        ids=geAddress.ids;
        w=geAddress.weights;
        region=geAddress.region;
    }
    bool found=false;
    if(!hit || !needsBroad)
        found=baseLightmap(hit,sdx,sdy,n,irradiance,fallbackWeight,reflectedAxis,needsBroad,broadRadiance);
    if(!hit)return found;
#ifdef GENGINE_SURFACE_REGIONS
    if(region)regionLight(ids.x,sh);
    else
#endif
        panelLight(ids,w,sh);
    irradiance=bakedIrradiance(dot(g,fs_in.Normal)<0.?-n:n,sh);
    broadRadiance=needsBroad?bakedIrradiance(reflectedAxis,sh):vec3(0.);
    fallbackWeight=0.;
    return true;
}
#endif

bool lightmapIrradiance(vec3 n, out vec3 irradiance, out float fallbackWeight)
{
    vec3 unused;
    return lightmapIrradiance(n,irradiance,fallbackWeight,n,false,unused);
}

// A smooth geometric edge permits a transition, but does not establish
// visibility of the sky or a capture. Compare the two linear receiver
// responses, including colour, after both have evaluated the actual normal.
float compatibleFade(vec3 mapped, vec3 provider, float edge)
{
    vec3 relative=abs(provider-mapped)/max(max(provider,mapped),vec3(0.01));
    float mismatch=max(relative.r,max(relative.g,relative.b));
    return edge*(1.0-smoothstep(0.05,0.20,mismatch));
}
#endif

vec3 environmentDirection(vec3 v, vec2 yaw)
{
    return vec3(yaw.x * v.x - yaw.y * v.z, v.y, yaw.y * v.x + yaw.x * v.z);
}

#ifdef GENGINE_REFLECTION_VISIBILITY
layout(binding=24) uniform sampler2DArray geReflectionDepth;
uniform vec3 geVisibilityCenter, geVisibilityHalf;
uniform vec4 geVisibilityCapture; // Capture origin and maximum radial depth, or zero.

// Each orthographic layer measures the first real opaque surface seen from
// outside the scene. Compare before filtering to keep thin blockers opaque.
float exteriorVisibility(vec3 direction, int layer, vec3 point, vec3 geometricNormal)
{
    vec3 up = abs(direction.y) > .9 ? vec3(0,0,1) : vec3(0,1,0);
    vec3 u = normalize(cross(up,direction)), v = cross(direction,u);
    vec3 extent = vec3(dot(abs(u),geVisibilityHalf),dot(abs(v),geVisibilityHalf),dot(abs(direction),geVisibilityHalf));
    vec3 at = vec3(dot(point,u),dot(point,v),-dot(point,direction)) / (2.0*extent) + .5;
    if(any(lessThan(at.xy,vec2(0))) || any(greaterThan(at.xy,vec2(1))) || at.z<0.0)return 1.0;
    float resolution = float(textureSize(geReflectionDepth,0).x);
    float slope = length(vec2(dot(geometricNormal,u)*extent.x,dot(geometricNormal,v)*extent.y));
    float bias = 2.0/65535.0 + min(2.0*max(extent.x,extent.y),slope/max(.1,abs(dot(geometricNormal,direction))))/(resolution*extent.z);
    vec4 z = textureGather(geReflectionDepth,vec3(at.xy,float(layer)),0);
    vec4 visible = step(vec4(min(at.z,1.0)-bias),z);
    vec2 f = fract(at.xy*resolution-.5);
    return mix(mix(visible.w,visible.z,f.x),mix(visible.x,visible.y,f.x),f.y);
}

vec3 atlasDirection(int layer)
{
    if(layer<6){
        vec3 d=vec3(0);
        d[layer%3]=layer<3 ? 1.0 : -1.0;
        return d;
    }
    int bits=layer-6;
    return (2.0*vec3(bvec3((bits&1)!=0,(bits&2)!=0,(bits&4)!=0))-1.0)*.577350269;
}

float sharpSkyVisibility(vec3 ray,vec3 point,vec3 normal)
{
    // Piecewise-continuous interpolation on the enclosing spherical triangle.
    vec3 a=abs(ray);
    float corner=min(a.x,min(a.y,a.z));
    vec3 weights=a-corner;
    int layer=6+int(ray.x>=0.0)+2*int(ray.y>=0.0)+4*int(ray.z>=0.0);
    float cw=corner*1.73205081;
    float value=cw*exteriorVisibility(atlasDirection(layer),layer,point,normal);
    for(int i=0;i<3;++i)if(weights[i]>0.0){
        int face=i+(ray[i]<0.0 ? 3 : 0);
        value+=weights[i]*exteriorVisibility(atlasDirection(face),face,point,normal);
    }
    return value/(cw+dot(weights,vec3(1)));
}

vec3 skyTransmission(vec3 point,vec3 N,vec3 V,vec3 ray,float roughness,vec2 yaw,float lastMip,vec3 normal,
                     bool uncharted,vec3 diffuseNormal,inout vec3 diffuseSky)
{
    if(any(greaterThan(abs(point),geVisibilityHalf)))return vec3(1);
#if defined(GENGINE_SPATIAL_LIGHTMAP) && defined(GENGINE_DIRECTIONAL_LIGHTMAP)
    if(roughness<=.17 && !uncharted && geChartExterior>=0.)return vec3(geChartExterior);
#endif
    float sharp=roughness<.4 ? sharpSkyVisibility(ray,point,normal) : 0.0;
    if(roughness<=.17 && !uncharted)return vec3(sharp);
    vec3 total=vec3(0),visible=vec3(0);
    vec3 sky=vec3(0),openSky=vec3(0);
    float alpha2=pow(max(roughness,.2),4.0);
    // Rough GGX lobes receive incident radiance across the hemisphere. The
    // ratio retains the existing prefilter when all exterior sources are open.
    // The six axes and eight corners form seven antipodal pairs. Only
    // one direction per pair can have a positive cosine. Keep both sides
    // when an uncharted diffuse normal opposes the reflection hemisphere.
    bool bothSides=uncharted && dot(N,diffuseNormal)<0.;
    for(int i=0;i<(bothSides ? 14 : 7);++i){
        int layer=bothSides || i<3 ? i : i+3;
        vec3 d=atlasDirection(layer);
        float nl=dot(N,d);
        if(!bothSides && nl<0.){
            layer=i<3 ? i+3 : 19-layer;
            d=-d;
            nl=-nl;
        }
        nl=max(nl,0.);
        float cosine=uncharted ? max(dot(diffuseNormal,d),0.) : 0.;
        if(nl+cosine<=0.)continue;
        float nh=clamp(dot(N,unitOr(V+d,N)),0.0,1.0);
        float den=1.0-(1.0-alpha2)*nh*nh;
        vec3 incident=textureLod(gePrefiltered,environmentDirection(d,yaw),.35*lastMip).rgb;
        vec3 weight=incident*(nl/(den*den));
        total+=weight;
        float through=dot(normal,d)>0.0 ? exteriorVisibility(d,layer,point,normal) : 0.;
        visible+=weight*through;
        // An absent chart can expose the distant environment even when
        // the probe is fading behind solid walls. Reuse the same depths
        // for the cosine lobe. Only the exterior term sees this visibility.
        if(uncharted){
            sky+=incident*cosine;
            openSky+=incident*cosine*through;
        }
    }
    if(uncharted){
        vec3 fraction=openSky/max(sky,vec3(1e-8));
        diffuseSky*=mix(fraction,vec3(1.),lessThanEqual(sky,vec3(1e-8)));
    }
    return mix(vec3(sharp),visible/max(total,vec3(1e-8)),smoothstep(.17,.4,roughness));
}

float captureDepth(vec3 dir)
{
    vec2 uv=vec2(atan(dir.z,dir.x)/(2.0*PI),asin(clamp(dir.y,-1.0,1.0))/PI)+.5;
    return textureLod(geReflectionDepth,vec3(uv,14),0.0).r*geVisibilityCapture.w;
}

#ifdef GENGINE_REFLECTION_RADIANCE
layout(binding=26) uniform sampler2DArray geReflectionPlanes;
layout(binding=27) uniform sampler2DArray geReflectionPanorama;
uniform bool geHasReflectionRadiance;
// Receiver plane, virtual origin and width, horizontal axis and vertical
// shift, proxy distances and encoding scale, volume origin, minimum, maximum.
uniform vec4 geReflectionProjection[7];

vec3 projectLayers(vec3 fallback,vec3 ray,vec3 geometric,float roughness)
{
    vec4 plane=geReflectionProjection[0];
    vec4 eye=geReflectionProjection[1];
    vec4 view=geReflectionProjection[2];
    vec4 layers=geReflectionProjection[3];
    float distanceToPlane=dot(plane.xyz,fs_in.FragPos)-plane.w;
    float facing=dot(plane.xyz,ray),forward=dot(view.xyz,ray);
    if(abs(distanceToPlane)>.02 || dot(plane.xyz,geometric)<.999 ||
       facing<=.001 || forward<=.001)return fallback;
    // Intersect the reflected *world* ray. Near trim follows the receiving
    // plane. The two more distant layers are axial slices in probe space.
    vec3 offset=fs_in.FragPos-eye.xyz;
    float z=dot(offset,view.xyz);
    vec3 across=cross(vec3(0,1,0),view.xyz);
    vec4 composite=vec4(0.);
    for(int i=0;i<3;++i){
        float t=i==0 ? (layers.x-distanceToPlane)/facing : (layers[i]-z)/forward;
        if(t<=0.)continue;
        vec3 at=offset+t*ray;
        float depth=dot(at,view.xyz);
        if(depth<=.001)continue;
        vec2 uv=vec2(-dot(at,across),at.y)/(depth*eye.w);
        uv=vec2(uv.x,2.*(uv.y-view.w))+.5;
        vec2 edge=min(uv,1.-uv);
        float coverage=smoothstep(0.,.04,min(edge.x,edge.y));
        vec4 layer=textureLod(geReflectionPlanes,vec3(uv,float(i)),0.);
        composite+=(1.-composite.a)*coverage*layer;
    }
    // Outside the capture frustum continue the same far-plane intersection
    // into the existing cube. Its influence box is not a façade depth.
    if(composite.a<1. && layers.z>z){
        vec3 hit=fs_in.FragPos-geLocalOrigin.xyz+ray*((layers.z-z)/forward);
        fallback=textureLod(geLocalPrefiltered,unitOr(hit,ray),roughness*geLocalMaximum.w).rgb*geLocalOrigin.w;
    }
    vec3 local=composite.rgb*layers.w*geLocalOrigin.w+fallback*(1.-composite.a);
    return mix(local,fallback,smoothstep(0.,.17,roughness));
}

vec2 panoramaUV(vec3 v)
{
    return vec2(atan(v.z,v.x)/(2.*PI),asin(clamp(v.y,-1.,1.))/PI)+.5;
}

float volumeCoverage()
{
    vec3 edge=min(fs_in.FragPos-geReflectionProjection[5].xyz,geReflectionProjection[6].xyz-fs_in.FragPos);
    return smoothstep(0.,geReflectionProjection[4].w,min(edge.x,min(edge.y,edge.z)));
}

// The peak of a rough GGX lobe moves off the mirror vector towards N.
// Frostbite course notes, listing 21. The atlas and panorama need unit axes.
vec3 dominantReflection(vec3 n,vec3 mirror,float r)
{
    float alpha=r*r;
    float smoothness=1.-alpha;
    return unitOr(mix(n,mirror,smoothness*(sqrt(smoothness)+alpha)),n);
}

// Fdez-Aguera, JCGT 2019, eq. 18. A+B is the directional albedo of
// a white conductor. Return only the multiple-scattering share of the
// available energy. Both terms use the same oriented N.V and GGX LUT.
vec3 scatteredWeight(vec2 ab,vec3 singleScatter,vec3 f0)
{
    float missing=clamp(1.-ab.x-ab.y,0.,1.);
    vec3 average=f0+(1.-f0)/21.;
    vec3 bounce=missing*average;
    return min(1.-singleScatter,singleScatter*bounce/max(1.-bounce,vec3(1.e-6)));
}

vec3 volumeReflection(vec3 outside,vec3 ray,float r)
{
    vec4 capture=geReflectionProjection[4];
    float w=volumeCoverage();
    if(w==0.)return outside;
    // The filtered panorama already includes the sky. It replaces the
    // corresponding fraction of the exterior term rather than adding to it.
    if(r<.4){
        vec3 v=fs_in.FragPos-capture.xyz;
        float d=textureLod(geReflectionPanorama,vec3(panoramaUV(ray),0),0.).a;
        float along=dot(v,ray);
        float t=sqrt(max(0.,along*along+d*d-dot(v,v)))-along;
        float range=length(v);
        if(t>0. && d>max(range,.0001)){
            vec3 projected=normalize(v+t*ray);
            float support=smoothstep(0.,.5,1.-range/d);
            ray=unitOr(mix(ray,projected,support*(1.-smoothstep(.17,.4,r))),ray);
        }
    }
    vec3 room=textureLod(geReflectionPanorama,vec3(panoramaUV(ray),0),r*5.).rgb;
    return mix(outside,room*geLocalOrigin.w,w);
}
#endif

vec3 filteredProbe(vec3 globalLight,vec3 ray,float r,float weight,vec3 side,bool current)
{
    if(weight<=0.)return globalLight;
    vec3 direction=unitOr(probeReflectionDirection(fs_in.FragPos,ray),ray);
    if(!current)
        return mix(globalLight,textureLod(geLocalPrefiltered,direction,r*geLocalMaximum.w).rgb*geLocalOrigin.w,weight);
    vec3 fromCapture=fs_in.FragPos-geLocalOrigin.xyz;
    float range=length(fromCapture);
    float footprint=max(.002,range*2.0*PI/float(textureSize(geReflectionDepth,0).x));
    float plane=-dot(side,fromCapture);
    if(plane< -footprint)return globalLight;
    float incidence=clamp(plane/max(range,footprint),0.,1.);
    // At wide roughness a single probe-to-receiver texel cannot classify a
    // whole lobe. Use projected support over its GGX width inside the volume.
    float broad=smoothstep(.17,.4,r);
    float confidence=smoothstep(0.,max(r*r,.0001),incidence);
    if(r<.4 && range>.0001){
        float reach=footprint/max(.1,incidence);
        float blocker=range-captureDepth(fromCapture/range);
        confidence=mix(1.-smoothstep(.5*reach,reach,blocker),confidence,broad);
    }
    if(confidence<=0.)return globalLight;
    weight*=confidence;
    if(r>=.4){
        vec3 room=textureLod(geLocalPrefiltered,ray,r*geLocalMaximum.w).rgb;
        return mix(globalLight,room*geLocalOrigin.w,weight);
    }
    float depth=captureDepth(direction);
    if(depth>=geVisibilityCapture.w*(1.0-1.0/65535.0))return globalLight;
    // Reproject a finite capture hit onto the receiver's ray. The authored
    // box supplies the initial direction; actual measured depth supplies range.
    float along=dot(fromCapture,ray);
    float discriminant=along*along+depth*depth-dot(fromCapture,fromCapture);
    if(discriminant>0.0){
        float t=sqrt(discriminant)-along;
        if(t>0.0){
            vec3 corrected=normalize(fromCapture+t*ray);
            if(abs(captureDepth(corrected)-depth)<max(footprint,depth*.1))direction=corrected;
        }
    }
    direction=unitOr(mix(direction,ray,broad),ray);
    vec3 local=textureLod(geLocalPrefiltered,direction,r*geLocalMaximum.w).rgb*geLocalOrigin.w;
    return mix(globalLight,local,weight);
}

vec3 visibleLocalReflection(vec3 globalLight,vec3 N,vec3 facing,vec3 V,float r,float weight,vec3 side)
{
    if(geLocalModes.x==0)return globalLight;
    bool current=geVisibilityHalf.x>0.0 && geVisibilityCapture.w>0.0 &&
                 all(equal(geLocalOrigin.xyz,geVisibilityCapture.xyz));
    vec3 ray=reflect(-V,current ? facing : N);
    vec3 result=filteredProbe(globalLight,ray,r,weight,side,current);
#ifdef GENGINE_REFLECTION_RADIANCE
    if(current && geHasReflectionRadiance){
        vec3 volumeRay=ray;
        if(r>.17){
            volumeRay=dominantReflection(facing,ray,r);
            if(r<.4)volumeRay=unitOr(mix(ray,volumeRay,smoothstep(.17,.4,r)),ray);
        }
        result=volumeReflection(result,volumeRay,r);
        if(r<.17)result=projectLayers(result,ray,side,r);
    }
#endif
    return result;
}
#endif

#if defined(GENGINE_SURFACE_MASK) || defined(GE_OPAQUE_SIDE)
// Use only finite, visible taps from this triangle side. The cuts and
// directional samples are independent of the source texture UV islands.
layout(std430,binding=11) readonly buffer SurfaceMasks { uint geMask[]; };
vec2 maskXY(uint i){return uintBitsToFloat(uvec2(geMask[i],geMask[i+1u]));}
vec3 maskXYZ(uint i){return uintBitsToFloat(uvec3(geMask[i],geMask[i+1u],geMask[i+2u]));}
float cutArea(vec2 p,vec2 q){return p.x*q.y-p.y*q.x;}
bool crossCut(vec2 x,vec2 y,vec2 a,vec2 b,vec2 dir,float e){
    float s=cutArea(dir,a-x),t=cutArea(dir,b-x);
    if(min(s,t)>e || max(s,t)<-e)return false;
    vec2 ab=b-a;
    float c=cutArea(ab,x-a),d=cutArea(ab,y-a);
    float tol=.000012*length(ab);
    return min(c,d)<=tol && max(c,d)>=-tol;
}
bool blockedCut(vec2 x,vec2 y,uint start,uint count){
    const float eps=.000012;
    vec2 low=min(x,y)-eps,high=max(x,y)+eps,dir=y-x;
    float e=eps*length(dir);
    if((count&0x40000000u)!=0u){
        uint buckets=(count&0x20000000u)!=0u?8u:4u;
        count&=65535u;
        uint groups=(count+31u)>>5u;
        vec2 lower=maskXY(start),ratio=maskXY(start+2u);
        // Saturate to the edge bins. Four masks describe all possible
        // X/Y overlaps for a group of 32 original directed segments.
        vec4 v=vec4(high,low)-lower.xyxy;
        uvec4 cell=uvec4(clamp(v*ratio.xyxy,vec4(0.),vec4(float(buckets-1u))))&(buckets-1u);
        uvec4 base=start+4u+(cell+uvec4(0,1,2,3)*buckets)*groups;
        uint pairs=start+4u+4u*buckets*groups;
        uint points=pairs+count;
        for(uint g=0u;g<groups;g++){
            uint bits=geMask[base.x+g]&geMask[base.y+g]&geMask[base.z+g]&geMask[base.w+g];
            while(bits!=0u){
                uint pair=geMask[pairs+(g<<5u)+uint(findLSB(bits))];
                bits&=bits-1u;
                vec2 a=maskXY(points+2u*(pair&65535u)),b=maskXY(points+2u*(pair>>16u));
                if(any(lessThan(max(a,b),low))||any(greaterThan(min(a,b),high)))continue;
                if(crossCut(x,y,a,b,dir,e))return true;
            }
        }
        return false;
    }
    for(uint j=0u;j<count;++j){
        uint i=start+4u*j;
        vec2 a=maskXY(i),b=maskXY(i+2u);
        if(any(lessThan(max(a,b),low))||any(greaterThan(min(a,b),high)))continue;
        if(crossCut(x,y,a,b,dir,e))return true;
    }
    return false;
}
// SLM2 stores a conservative radial bound for a dense triangle side.
// The diamond coordinate runs counterclockwise from the positive U axis.
// The offline projection rounds every distance down before packing it.
bool withinSector(vec2 delta,float distance2,float radius,uint start){
    vec2 v=abs(delta);
    float t=v.y/max(v.x+v.y,1.e-20);
    float arc=delta.x>=0. ? (delta.y>=0. ? t : 4.-t) : (delta.y>=0. ? 2.-t : 2.+t);
    uint i=min(uint(16.*arc),63u);
    uint bound=(geMask[start+(i>>2u)]>>(8u*(i&3u)))&255u;
    float reach=float(bound)*(radius/255.);
    return distance2<reach*reach;
}
bool sideIrradiance(uint first,vec3 n,out vec3 orientedNormal,out vec3 sh[9]){
    if(first==0u)return false;
    uint lane=2u*(first-1u+uint(gl_PrimitiveID))+(gl_FrontFacing?0u:1u);
    if(lane>=geMask[1u])return false;
    uint a=geMask[5u]+19u*lane;
    uint stop=geMask[a+18u];
    if(stop==0u)return false;
    vec3 u=maskXYZ(a+3u),v=maskXYZ(a+6u),oriented=cross(u,v);
    vec3 d=interpolateAtSample(fs_in.FragPos,gl_SampleID)-maskXYZ(a);
    if(abs(dot(d,oriented))>.0003)return false;
    vec2 p=vec2(dot(d,u),dot(d,v)),origin=maskXY(a+9u);
    vec2 ab=maskXY(a+11u)-origin,ac=maskXY(a+13u)-origin,ap=p-origin;
    float det=cutArea(ab,ac);
    if(abs(det)<=1.e-8)return false;
    vec2 bary=vec2(cutArea(ap,ac),cutArea(ab,ap))/det;
    if(min(bary.x,bary.y)<0. || bary.x+bary.y>1.)return false;
    uint cuts=geMask[6u]+4u*geMask[a+15u],count=geMask[a+16u];
    uint begin=geMask[7u]+16u*geMask[a+17u];
    float r=uintBitsToFloat(geMask[4u]);
    float total=0.;
    vec2 coeff[14];
    for(int j=0;j<14;++j)coeff[j]=vec2(0.);
    for(uint i=0u;i<stop;++i){
        uint z=begin+16u*i;
        vec2 xy=maskXY(z);
        float d2=dot(p-xy,p-xy);
        if(d2>=r*r)continue;
        if((count&0x80000000u)!=0u){
            if(!withinSector(p-xy,d2,r,cuts+16u*i))continue;
        }else if(blockedCut(p,xy,cuts,count))continue;
        float weight=1.-d2/(r*r);
        weight*=weight;
        total+=weight;
        for(int j=0;j<14;++j)coeff[j]+=weight*unpackHalf2x16(geMask[z+2u+uint(j)]);
    }
    if(total<=0.)return false;
    for(int j=0;j<4;++j){
        sh[2*j]=vec3(coeff[j*3],coeff[j*3+1].x)/total;
        sh[2*j+1]=vec3(coeff[j*3+1].y,coeff[j*3+2])/total;
    }
    sh[8]=vec3(coeff[12],coeff[13].x)/total;
    orientedNormal=dot(oriented,fs_in.Normal)<0.?-n:n;
    return true;
}
#endif
#ifdef GENGINE_SURFACE_MASK
uniform uint geMaskFirst;
struct SideLighting {
    vec3 diffuse;
    vec3 broad;
    float blend;
    bool found;
};
SideLighting lightCoverage(vec3 n,vec3 v,float r){
    SideLighting l=SideLighting(vec3(0.),vec3(0.),0.,false);
    float blend=0.;
#ifdef GENGINE_REFLECTION_VISIBILITY
    if(geLocalModes.x==0)blend=smoothstep(.17,.4,r);
#ifdef GENGINE_REFLECTION_RADIANCE
    // Keep the same angular crossover and curvature rejection as the
    // opaque receiver. Do not replace a narrow lobe with band-limited SH.
    if(geHasReflectionRadiance && geLocalModes.x!=0 && geVisibilityCapture.w>0. &&
       all(equal(geLocalOrigin.xyz,geVisibilityCapture.xyz))){
        vec3 smoothNormal=unitOr(fs_in.Normal,n);
        vec3 du=dFdx(smoothNormal),dv=dFdy(smoothNormal);
        vec3 dx=dFdx(fs_in.FragPos),dy=dFdy(fs_in.FragPos);
        float texel=2.*min(geVisibilityHalf.x,geVisibilityHalf.z)/float(textureSize(geReflectionDepth,0).x);
        float turn2=texel*texel*(dot(du,du)+dot(dv,dv));
        float width2=max(1.e-18,r*r*r*r*(dot(dx,dx)+dot(dy,dy)));
        blend=smoothstep(.4,.7,r)*(1.-smoothstep(.25*width2,width2,turn2));
    }
#endif
    if(geVisibilityHalf.x<=0. || any(greaterThan(abs(interpolateAtCentroid(fs_in.FragPos)-geVisibilityCenter),geVisibilityHalf)))
        blend=0.;
#endif
    vec3 axis,sh[9];
    if(!sideIrradiance(geMaskFirst,n,axis,sh))return l;
    l.diffuse=bakedIrradiance(axis,sh);
    l.found=true;
    if(blend>0.){
        vec3 ray=reflect(-v,n);
#ifdef GENGINE_REFLECTION_RADIANCE
        ray=dominantReflection(axis,ray,r);
#endif
        l.broad=bakedIrradiance(ray,sh);
        l.blend=blend;
    }
    return l;
}
void applyCoverage(SideLighting side,inout vec3 ambient,inout vec3 reflected){
    if(!side.found)return;
    ambient=side.diffuse;
    if(side.blend>0.)reflected=mix(reflected,side.broad,side.blend);
}
#endif

vec3 indirectPBR(vec3 N, vec3 V, vec3 F0, vec3 albedo, float metallic, float roughness,
                 float ao, vec2 yaw, float radiance, float lastMip)
{
    float r = clamp(roughness, 0.0, 1.0);
#ifdef GENGINE_SURFACE_MASK
    SideLighting side=lightCoverage(N,V,r);
#endif
    vec2 ab = textureLod(geBrdfLut, vec2(clamp(dot(N,V), 0.0, 1.0), r), 0.0).rg;
    vec3 specularWeight = clamp(F0 * ab.x + ab.y, 0.0, 1.0);
    vec3 diffuseWeight = (1.0 - specularWeight) * (1.0 - metallic) * albedo;
#ifdef GENGINE_REFLECTION_VISIBILITY
    vec3 geometric=unitOr(cross(dFdx(fs_in.FragPos),dFdy(fs_in.FragPos)),N);
    vec3 facing=dot(geometric,fs_in.Normal)<0.0 ? -N : N;
    vec3 ray=reflect(-V,facing);
#if defined(GENGINE_REFLECTION_RADIANCE) && defined(GENGINE_LOCAL_PROBE) && !defined(GENGINE_IRRADIANCE_FIELD)
    bool finiteCapture=geHasReflectionRadiance && geLocalModes.x!=0 && geVisibilityCapture.w>0. &&
                       all(equal(geLocalOrigin.xyz,geVisibilityCapture.xyz));
    // Use the cosine-band field only for wide lobes. Preserve the resolved
    // glass, parallax and local-probe paths through the narrow-lobe range.
    float broadMix=finiteCapture ? smoothstep(.4,.7,r) : 0.;
#endif
    // Pixel-centre interpolation can extrapolate outside the visibility
    // bounds at MSAA silhouettes. Retry there only, at a covered location.
    vec3 point=fs_in.FragPos-geVisibilityCenter;
    bool escaped=geVisibilityHalf.x>0. && any(greaterThan(abs(point),geVisibilityHalf));
    if(escaped)point=interpolateAtCentroid(fs_in.FragPos)-geVisibilityCenter;
#if defined(GENGINE_DIRECTIONAL_LIGHTMAP) && defined(GENGINE_LOCAL_PROBE) && !defined(GENGINE_IRRADIANCE_FIELD)
    vec3 mapped,broad;
    float fallbackWeight;
    bool chartReflection=geLocalModes.x==0 && geVisibilityHalf.x>0. && r>.17 &&
                         all(lessThanEqual(abs(point),geVisibilityHalf));
    vec3 lookupAxis=ray;
#ifdef GENGINE_REFLECTION_RADIANCE
    if(broadMix>0.){
        chartReflection=true;
        lookupAxis=dominantReflection(facing,ray,r);
    }
#endif
    bool hasLightmap=lightmapIrradiance(N,mapped,fallbackWeight,lookupAxis,chartReflection,broad);
    chartReflection=chartReflection && hasLightmap;
    float chartBlend=smoothstep(.17,.4,r);
#ifdef GENGINE_REFLECTION_RADIANCE
    // A flat patch cannot represent a smoothly curving reflector when its
    // normal turns by a lobe width within one visibility texel. Use the
    // continuous probe there. Ignore normal-map detail in this test.
    // The inverse transpose includes model scale. Only the change in
    // direction is curvature, even for geometry imported in other units.
    vec3 smoothNormal=unitOr(fs_in.Normal,geometric);
    vec3 du=dFdx(smoothNormal),dv=dFdy(smoothNormal);
    vec3 dx=dFdx(fs_in.FragPos),dy=dFdy(fs_in.FragPos);
    if(finiteCapture){
        float texel=2.*min(geVisibilityHalf.x,geVisibilityHalf.z)/float(textureSize(geReflectionDepth,0).x);
        float turn2=texel*texel*(dot(du,du)+dot(dv,dv));
        float width2=max(1.e-18,r*r*r*r*(dot(dx,dx)+dot(dy,dy)));
        chartBlend=broadMix*(1.-smoothstep(.25*width2,width2,turn2));
    }
#endif
#endif
#if defined(GENGINE_SURFACE_LIGHTING) && defined(GENGINE_LOCAL_PROBE) && !defined(GENGINE_IRRADIANCE_FIELD) && !defined(GENGINE_STATIC_SUPPORT_DIAGNOSTIC)
    if(chartReflection && chartBlend==1. && fallbackWeight==0. && geVisibilityHalf.x>0.){
        vec2 facingAB=textureLod(geBrdfLut,vec2(clamp(dot(facing,V),0.0,1.0),r),0.0).rg;
        vec3 sw=clamp(F0*facingAB.x+facingAB.y,0.0,1.0);
        vec3 dw=diffuseWeight;
        vec3 added=vec3(0.);
#ifdef GENGINE_REFLECTION_RADIANCE
        if(broadMix>0.){
            vec3 multiple=scatteredWeight(facingAB,sw,F0)*broadMix;
            added=multiple*mapped;
            dw=(1.-sw-multiple)*(1.-metallic)*albedo;
        }
#endif
        return (dw*mapped + sw*broad + added)*ao;
    }
#endif
#endif
    // The irradiance cube stores E/pi. Both cubes share a radiance scale; the LUT is dimensionless.
    vec3 diffuse = textureLod(geIrradiance, environmentDirection(N, yaw), 0.0).rgb;
#ifdef GENGINE_LOCAL_PROBE
    // Only the open-sky approximation needs calibration. Charts and local
    // diffuse captures already contain E/pi from the authored lighting rig.
    diffuse *= geFallbackSkyScale;
#endif
    vec3 reflected = environmentDirection(reflect(-V,N), yaw);
    vec3 specular = textureLod(gePrefiltered, reflected, r * lastMip).rgb;
#ifdef GENGINE_REFLECTION_VISIBILITY
    if(geVisibilityHalf.x>0.0){
#if defined(GENGINE_DIRECTIONAL_LIGHTMAP) && defined(GENGINE_LOCAL_PROBE) && !defined(GENGINE_IRRADIANCE_FIELD)
        // The existing sharp-to-broad crossover also applies to charts.
        // For a diffuse-only probe the exterior test alone cannot supply
        // reflected light from the occluders. Replace just the broad term.
        if(chartReflection && (geLocalModes.x==0 || chartBlend==1.)){
            if(chartBlend<1.)specular*=sharpSkyVisibility(ray,point,geometric);
        }else
#endif
        {
            bool uncharted=false;
            vec3 diffuseNormal=facing;
#if defined(GENGINE_LOCAL_PROBE) && !defined(GENGINE_IRRADIANCE_FIELD)
            // Binding a table says nothing about this side. Test the exterior
            // term on the same covered point in both depth-only programs.
            // The zero-fade total chart below already includes the sky.
            bool needsExterior=geLocalModes.x==0;
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
            needsExterior=needsExterior && !hasLightmap;
#endif
            uncharted=needsExterior && geLocalModes.y!=0 && all(lessThanEqual(abs(point),geVisibilityHalf));
            // An uncharted silhouette can interpolate a normal facing away
            // from the eye. Choose its visible hemisphere for the specular
            // lobe and Fresnel. The mirror vector is invariant to this sign.
            if(needsExterior && dot(facing,V)<0.)facing=-facing;
#endif
#ifdef GENGINE_REFLECTION_RADIANCE
            // Fully covered volume samples replace the exterior term. The
            // diffuse-only provider still needs the sky even in this case.
            bool covered=geHasReflectionRadiance && geLocalModes.x!=0 && geVisibilityCapture.w>0. &&
                         all(equal(geLocalOrigin.xyz,geVisibilityCapture.xyz)) && volumeCoverage()==1.;
            if(!covered)
#endif
                specular*=skyTransmission(point,facing,V,ray,r,yaw,lastMip,geometric,uncharted,diffuseNormal,diffuse);
        }
        vec2 facingAB=textureLod(geBrdfLut,vec2(clamp(dot(facing,V),0.0,1.0),r),0.0).rg;
        specularWeight=clamp(F0*facingAB.x+facingAB.y,0.0,1.0);
        ab=facingAB;
    }
#endif
#ifdef GENGINE_IRRADIANCE_FIELD
    vec3 reflectedLight=specular*radiance;
    if(geLocalModes.x!=0){
        vec3 edge=min(fs_in.FragPos-geLocalMinimum.xyz,geLocalMaximum.xyz-fs_in.FragPos);
        float w=smoothstep(0.0,geLocalMinimum.w,min(edge.x,min(edge.y,edge.z)));
#ifdef GENGINE_REFLECTION_VISIBILITY
        reflectedLight=visibleLocalReflection(reflectedLight,N,facing,V,r,w,geometric);
#else
        if(w>0.0){
            vec3 direction=probeReflectionDirection(fs_in.FragPos,reflect(-V,N));
            reflectedLight=mix(reflectedLight,textureLod(geLocalPrefiltered,direction,r*geLocalMaximum.w).rgb*geLocalOrigin.w,w);
        }
#endif
    }
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
    vec3 mapped;
    float fallbackWeight;
    if(lightmapIrradiance(N,mapped,fallbackWeight)){
        if(fallbackWeight>0.0){
            vec3 provider=fieldIrradiance(N);
            mapped=mix(mapped,provider,compatibleFade(mapped,provider,fallbackWeight));
        }
        return (diffuseWeight*mapped + specularWeight*reflectedLight)*ao;
    }
#endif
    return (diffuseWeight*fieldIrradiance(N) + specularWeight*reflectedLight)*ao;
#elif defined(GENGINE_LOCAL_PROBE)
    vec3 edge = min(fs_in.FragPos - geLocalMinimum.xyz, geLocalMaximum.xyz - fs_in.FragPos);
    float weight = smoothstep(0.0, geLocalMinimum.w, min(edge.x, min(edge.y, edge.z)));
#ifdef GENGINE_REFLECTION_RADIANCE
    bool volume=geHasReflectionRadiance && geLocalModes.x!=0;
#else
    const bool volume=false;
#endif
    float secondaryWeight = 0.0;
    if (geSecondaryBlend > 0.0)
        secondaryWeight = diffuseSampleWeight(geSecondaryOrigin.xyz, geSecondaryMinimum, geSecondaryMaximum, geSecondaryBlend);
    float roomWeight = 0.0;
    if (geRoomBlend > 0.0)
        roomWeight = diffuseSampleWeight(geRoomOrigin, geRoomMinimum, geRoomMaximum, geRoomBlend);
#if defined(GENGINE_STATIC_SUPPORT_DIAGNOSTIC) && defined(GENGINE_REFLECTION_VISIBILITY)
    // Debug display of provider availability before AO, material or lighting.
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
    if(hasLightmap)return vec3(0.,1.,0.);
#endif
    if((geLocalModes.y!=0 && weight>0.) || roomWeight>0. || secondaryWeight>0.)return vec3(0.,0.,1.);
    return vec3(1.,0.,0.);
#endif
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
#ifndef GENGINE_REFLECTION_VISIBILITY
    vec3 mapped;
    float fallbackWeight;
    bool hasLightmap=lightmapIrradiance(N,mapped,fallbackWeight);
#endif
    if (hasLightmap || volume || weight > 0.0 || secondaryWeight > 0.0 || roomWeight > 0.0) {
#else
    if (volume || weight > 0.0 || secondaryWeight > 0.0 || roomWeight > 0.0) {
#endif
        vec3 reflectedLight = specular * radiance;
        vec3 ambientLight = diffuse * radiance;
        vec3 scatterLight = vec3(0.);
#ifdef GENGINE_REFLECTION_VISIBILITY
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
        // A surface chart includes finite hits and sky in the same units.
        // At full coverage it replaces both the volume and the exterior.
        if(chartReflection && chartBlend==1.)reflectedLight=broad;
        else {
#endif
            reflectedLight=visibleLocalReflection(reflectedLight,N,facing,V,r,weight,geometric);
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
            if(chartReflection)reflectedLight=mix(reflectedLight,broad,chartBlend);
        }
#endif
#ifdef GENGINE_REFLECTION_RADIANCE
        if(broadMix>0.){
            // Redistribute the lost energy once. The last panorama mip
            // (alpha=1, N=V) is a cosine convolution, just like mapped E/pi.
            vec3 multiple=scatteredWeight(ab,specularWeight,F0)*broadMix;
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
            if(hasLightmap)scatterLight=multiple*mapped;
            else
#endif
            {
                multiple*=volumeCoverage();
                if(any(greaterThan(multiple,vec3(0.))))
                    scatterLight=multiple*textureLod(geReflectionPanorama,vec3(panoramaUV(facing),0),5.).rgb*geLocalOrigin.w;
            }
            diffuseWeight=(1.-specularWeight-multiple)*(1.-metallic)*albedo;
        }
#endif
#else
        if (geLocalModes.x != 0 && weight > 0.0) {
            vec3 direction = probeReflectionDirection(fs_in.FragPos, reflect(-V, N));
            vec3 room = textureLod(geLocalPrefiltered, direction, r * geLocalMaximum.w).rgb;
            reflectedLight = mix(reflectedLight, room * geLocalOrigin.w, weight);
        }
#endif
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
        if(hasLightmap && fallbackWeight==0.0)return (diffuseWeight*mapped + specularWeight*reflectedLight + scatterLight)*ao;
#endif
        if (geLocalModes.y != 0 && weight > 0.0) {
            vec3 room = textureLod(geLocalIrradiance, N, 0.0).rgb;
            float diffuseCoverage = geSecondaryBlend > 0.0 ? weight * sampleFacing(geLocalOrigin.xyz) : weight;
            ambientLight = mix(ambientLight, room * geLocalOrigin.w, diffuseCoverage);
        }
        if (secondaryWeight > 0.0)
            ambientLight = mix(ambientLight, bakedIrradiance(N, geSecondarySH) * geSecondaryOrigin.w, secondaryWeight);
        if (roomWeight > 0.0)
            ambientLight = mix(ambientLight, bakedIrradiance(N, geRoomSH), roomWeight);
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
        if(hasLightmap)ambientLight=mix(mapped,ambientLight,compatibleFade(mapped,ambientLight,fallbackWeight));
#endif
#ifdef GENGINE_SURFACE_MASK
        applyCoverage(side,ambientLight,reflectedLight);
#endif
        return (diffuseWeight * ambientLight + specularWeight * reflectedLight + scatterLight) * ao;
    }
#endif
#ifdef GENGINE_SURFACE_MASK
    vec3 ambient=diffuse*radiance,exterior=specular*radiance;
    applyCoverage(side,ambient,exterior);
    return (diffuseWeight*ambient+specularWeight*exterior)*ao;
#else
    return (diffuseWeight * diffuse + specularWeight * specular) * (ao * radiance);
#endif
}
#endif

vec3 directBRDF(DirectSurface s, vec3 L)
{
    float nl = dot(s.N, L);
    if (nl <= 0.0) return vec3(0);
    vec3 sum = s.V + L;
    float squareLength = dot(sum, sum);
    if (squareLength <= 1e-12) return vec3(0);
    vec3 H = sum * inversesqrt(squareLength);
    float nh = clamp(dot(s.N, H), 0.0, 1.0);
    // |N x H|Â² retains the narrow glossy peak when N.H rounds to one.
    vec3 perpendicular = cross(s.N, H);
    float width = dot(perpendicular, perpendicular) + s.alphaSquared * nh * nh;
    float distribution = s.alphaSquared / (PI * width * width);
    float grazing = 1.0 - clamp(dot(s.V, H), 0.0, 1.0);
    float g2 = grazing * grazing;
    vec3 fresnel = s.F0 + (1.0 - s.F0) * (g2 * g2 * grazing);
#ifdef GENGINE_CORRELATED_DIRECT
    float lightRoot=sqrt(s.alphaSquared+(1.0-s.alphaSquared)*nl*nl);
    float specular=s.ndotV>0.0 ? .5*distribution/(nl*s.smithViewRoot+s.ndotV*lightRoot) : 0.0;
#else
    float specular = distribution * s.viewVisibility / (nl * (1.0 - s.smithK) + s.smithK);
#endif
    return nl * ((1.0 - fresnel) * s.diffuse + fresnel * specular);
}

// array of offset direction for sampling
// Link-time uniform defaults keep indexed taps in uniform storage across filters.
#ifdef PROFILE_SHADOW_RECEIVER
#define GE_FILTER_OFFSETS const
#else
#define GE_FILTER_OFFSETS uniform
#endif
GE_FILTER_OFFSETS vec3 gridSamplingDisk[20] = vec3[]
(
   vec3(1, 1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1), vec3(-1, 1,  1), 
   vec3(1, 1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1), vec3(-1, 1, -1),
   vec3(1, 1,  0), vec3( 1, -1,  0), vec3(-1, -1,  0), vec3(-1, 1,  0),
   vec3(1, 0,  1), vec3(-1,  0,  1), vec3( 1,  0, -1), vec3(-1, 0, -1),
   vec3(0, 1,  1), vec3( 0, -1,  1), vec3( 0, -1, -1), vec3( 0, 1, -1)
);

uniform mat4 u_view;
uniform vec2 u_tiling;

#if defined(GENGINE_MESH_LIGHTS) && defined(GENGINE_TYPED_MATERIAL)
// Each sample represents one stratum. Integrate across its UV footprint
// before the linear resolve. Scaling both gradients keeps the aspect
// ratio and uses the original anisotropic sampler and authored mip chain.
vec4 meTexel(sampler2D image,vec2 st) {
    float width=inversesqrt(float(max(1,gl_NumSamples)));
    return textureGrad(image,st,dFdx(st)*width,dFdy(st)*width);
}
vec4 meSurfaceTexel(sampler2D image,vec2 uv,vec3 localPosition,vec3 localNormal) {
    if(frameMapping!=0)return geSampleSurface(image,uv,localPosition,localNormal);
    return meTexel(image,uv*frameTiling);
}
#else
#define meTexel texture
#define meSurfaceTexel geSampleSurface
#endif

vec4 geBaseSample()
{
#ifdef GENGINE_TYPED_MATERIAL
#if defined(GENGINE_SURFACE_MASK) || defined(GENGINE_MESH_LIGHTS)
    vec2 uv=interpolateAtSample(fs_in.TexCoords,gl_SampleID);
    return frameHasBaseColor ? meSurfaceTexel(albedoMap, uv,
#else
    return frameHasBaseColor ? meSurfaceTexel(albedoMap, fs_in.TexCoords,
#endif
        fs_in.LocalPosition, fs_in.LocalNormal) : vec4(1.0);
#else
    return texture(albedoMap, fs_in.TexCoords * u_tiling);
#endif
}

layout (std140) uniform LightSpaceMatrices
{
    mat4 lightSpaceMatrices[16];
};

uniform float cascadePlaneDistances[16];
uniform int cascadeCount;   // number of frusta - 1


// calculate shadow for point lights
float ShadowCalculation(vec3 fragPosWorldSpace);



float CascadeShadowCalculation(vec3 fragPosWorldSpace)
{
    // select cascade layer
    vec4 fragPosViewSpace = u_view * vec4(fragPosWorldSpace, 1.0);
    float depthValue = abs(fragPosViewSpace.z);

    int layer = -1;
    for (int i = 0; i < cascadeCount; ++i)
    {
        if (depthValue < cascadePlaneDistances[i])
        {
            layer = i;
            break;
        }
    }
    if (layer == -1)
    {
        layer = cascadeCount;
    }

    vec4 fragPosLightSpace = lightSpaceMatrices[layer] * vec4(fragPosWorldSpace, 1.0);
    // perform perspective divide
    vec3 projCoords = fragPosLightSpace.xyz / fragPosLightSpace.w;
    // transform to [0,1] range
    projCoords = projCoords * 0.5 + 0.5;

    // get depth of current fragment from light's perspective
    float currentDepth = projCoords.z;

    // keep the shadow at 0.0 when outside the far_plane region of the light's frustum.
    if (currentDepth > 1.0)
    {
        return 0.0;
    }
    // The orthographic matrix rows convert world distances to clip distances.
    // Convert one diagonal shadow texel to depth-buffer units. The two factors
    // of two from the texture and depth mappings cancel.
    vec2 texelSize = 1.0 / vec2(textureSize(shadowMap, 0).xy);
    mat3 axes = transpose(mat3(lightSpaceMatrices[layer]));
    vec2 worldScale = vec2(length(axes[0]), length(axes[1]));
    float texelDepth = length(axes[2]) * length(texelSize / worldScale);
    float cosine = clamp(dot(normalize(fs_in.Normal), lightDir), 0.0, 1.0);
    float slope = sqrt(max(0.0, 1.0 - cosine * cosine)) / max(cosine, 0.1);
    // A nearest-filtered 3x3 tap can land 1.5 texels from the receiver.
    float bias = max(4.0 * 1.1920929e-7, texelDepth * (0.25 + 1.5 * slope));

    // PCF
    float shadow = 0.0;
#ifdef GENGINE_VIEW_LIGHTS
    int kernel=int(geSplits[2].y);
#else
    const int kernel=1;
#endif
    for(int x = -kernel; x <= kernel; ++x)
    {
        for(int y = -kernel; y <= kernel; ++y)
        {
            float pcfDepth = texture(shadowMap, vec3(projCoords.xy + vec2(x, y) * texelSize, layer)).r;
            shadow += (currentDepth - bias) > pcfDepth ? 1.0 : 0.0;        
        }    
    }
    shadow /= 9.0;
        
    return shadow;
}

#ifndef GENGINE_PUNCTUAL_INV_RANGES
#define GENGINE_PUNCTUAL_INV_RANGES vec2(0.0)
#define GENGINE_POINT_FALLOFF vec2(0.0)
#define GENGINE_SPOT_FALLOFF vec2(0.0)
#define GENGINE_ANGULAR_FALLOFF 0.0
#endif

// Current mode keeps the released expression verbatim. Custom modes replace this window.
float finiteRangeWindow(float relativeDistance, vec2 shape)
{
    if (shape.x == 0.0)
        return smoothstep(0.0, 1.0, 2.0 * (1.0 - relativeDistance));
    float t = clamp(shape.y * (1.0 - relativeDistance), 0.0, 1.0);
    if (shape.x == 1.0) return smoothstep(0.0, 1.0, t);
    return shape.x == 2.0 ? t : t * t;
}

float spotWeight(float cosine, float innerCos, float outerCos, float relativeDistance,
                 vec2 shape, uint angularMode, bool finiteWindow)
{
    float cone = innerCos == outerCos ? step(outerCos, cosine)
        : clamp((cosine - outerCos) / (innerCos - outerCos), 0.0, 1.0);
    float weight = 1.0 - relativeDistance;
    weight *= weight;
    if (finiteWindow) {
        weight *= finiteRangeWindow(relativeDistance, shape);
        if (angularMode == 0u) cone = smoothstep(0.0, 1.0, cone);
        else if (angularMode == 2u) cone *= cone;
    }
    return cone * weight;
}

#ifdef GENGINE_VIEW_LIGHTS
layout(binding=17) uniform samplerCubeArray gePointPages[2];

GEngineLight geReceiverLight(uint index)
{
#ifndef PROFILE_SHADOW_RECEIVER
    if (geReceiverCounts.x + geReceiverCounts.y <= 16u) return geReceiverLights[index];
#endif
    return geLightRecords[index];
}
#ifdef PROFILE_SHADOW_RECEIVER
#define GE_VIEW_COUNTS geLightCounts
#else
#define GE_VIEW_COUNTS geReceiverCounts
#endif

GE_FILTER_OFFSETS vec2 geShadowDisk[12]=vec2[12](
    vec2(.18,.16),vec2(-.31,.12),vec2(.08,-.43),vec2(.49,.23),
    vec2(-.16,.59),vec2(-.52,-.36),vec2(.65,-.31),vec2(-.72,.29),
    vec2(.27,.78),vec2(-.28,-.82),vec2(.84,.42),vec2(.49,-.83));

// Compute the triangle plane before branching on material or cascade.
// A normal map and a smoothed vertex normal are not the rasterised plane.
vec3 geSunPlane;

float gePlaneDepth(vec2 uv, vec3 p, vec2 gradient, float texel)
{
    vec2 centre=(floor(uv/texel)+.5)*texel;
    return p.z+dot(centre-p.xy,gradient);
}

// Receiver-plane depth residuals at the four samples surrounding the
// projected point, in textureGather order. Negative means unoccluded.
vec4 geReceiverGaps(sampler2DArray page, vec3 at, vec3 p, vec2 gradient, float texel)
{
    vec2 base=(floor(at.xy/texel-.5)+.5)*texel;
    vec2 g=gradient*texel;
    vec4 z=vec4(p.z+dot(base-p.xy,gradient))+vec4(g.y,g.x+g.y,g.x,0.);
    return z-textureGather(page,at);
}

float geBilinear(vec4 samples, vec2 f)
{
    return mix(mix(samples.w,samples.z,f.x),mix(samples.x,samples.y,f.x),f.y);
}

// A disk smaller than a depth cell repeatedly addresses the same tap.
// With a separated blocker and a locally supported receiver, reconstruct
// the contour from the area and first differences of a 3x3 footprint.
// Return a negative value if a contact or a thin feature makes it ambiguous.
float geContourSample(sampler2DArray page, vec3 at, vec2 cell, float texel, float z,
                      vec2 gradient, float clearance, float radius)
{
    vec2 o=floor(at.xy/texel)*texel;
    vec2 g=gradient*texel;
    vec4 h=vec4(z)+vec4(-g.x,0.,-g.y,-g.x-g.y);
    vec4 a=h-textureGather(page,vec3(o,at.z));
    vec4 b=h+g.x-textureGather(page,vec3(o+vec2(texel,0.),at.z));
    vec4 c=h+g.y-textureGather(page,vec3(o+vec2(0.,texel),at.z));
    vec4 d=h+g.x+g.y-textureGather(page,vec3(o+texel,at.z));
    vec3 lo=vec3(a.w,a.z,b.z), mid=vec3(a.x,a.y,b.y), hi=vec3(c.x,c.y,d.y);
    vec3 x=step(lo,vec3(0.)), y=step(mid,vec3(0.)), w=step(hi,vec3(0.));
    // A 3x3 stencil spans two depth intervals between its outer centres.
    // A single interval can admit the far side of a nearby curved surface.
    vec3 span=vec3(2.*clearance);
    vec3 classified=x+y+w+step(span,lo)+step(span,mid)+step(span,hi);
    if(any(lessThan(classified,vec3(3.))) || any(lessThan(min(min(lo,mid),hi),vec3(-clearance))))return -1.;
    vec3 columns=x+y+w;
    vec2 edge=vec2(columns.z-columns.x,dot(w-x,vec3(1.)));
    if(dot(edge,edge)<=4.)return -1.;
    vec2 n=normalize(edge);
    // A straight edge through the centre cuts a square of width 3
    // along a chord of length 3/max(abs(n.x),abs(n.y)).
    float height=(dot(columns,vec3(1.))-4.5)*max(abs(n.x),abs(n.y))/3.;
    return smoothstep(-radius,radius,height+dot(cell-.5,n));
}

// Filter visibility, never blocker depth. Account for the plane separately
// at all four centres in the gather (upper left, upper right, lower right,
// lower left). A sub-texel contact keeps the original point comparison.
float geDiskSample(sampler2DArray page, vec3 at, vec3 p, vec2 gradient, float texel, float blend)
{
    if(blend<=0.)return step(gePlaneDepth(at.xy,p,gradient,texel),textureLod(page,at,0.).r);
    vec2 st=at.xy/texel-.5;
    vec2 f=fract(st);
    vec4 lit=step(geReceiverGaps(page,at,p,gradient,texel),vec4(0.));
    float smoothLit=geBilinear(lit,f);
    float nearest=f.y<.5 ? (f.x<.5 ? lit.w : lit.z) : (f.x<.5 ? lit.x : lit.y);
    return mix(nearest,smoothLit,blend);
}

// Spatial GELM and the corresponding surface programs keep the full
// finite-source kernel even in the single-directional-light variant.
#if defined(PROFILE_SHADOW_RECEIVER) && (defined(GENGINE_SURFACE_LIGHTING) || defined(GENGINE_SPATIAL_BOUNDS))
#define GE_SINGLE_SUN
#endif
#if defined(PROFILE_NO_FINITE_SUN) && !(defined(GE_SINGLE_SUN) && defined(GENGINE_SPATIAL_LIGHTMAP))
#define GE_PROFILE_POINT_SUN
#endif
#if defined(GENGINE_SURFACE_LIGHTING) || defined(GENGINE_SURFACE_MASK) || defined(GENGINE_SPATIAL_BOUNDS)
#define GE_SUN_BOUNDS
layout(std430,binding=5) readonly buffer SurfaceBounds { uint geFarDepth[]; };
bool geEntirelyBlocked(int layer,vec3 p,float texel,vec2 gradient,float clearance){
    int tileInfo=int(geSplits[5].w);
    if(layer<0 || layer>=(tileInfo&7))return false;
    int size=tileInfo>>3;
    ivec2 q=ivec2(p.xy/texel)>>4;
    // This tile and its neighbours enclose every search, centre, contour
    // and gather tap (12 texels plus the outer bilinear tap). Edges where
    // the sampler might address a border take the regular path.
    if(any(lessThan(q,ivec2(1))) || any(greaterThanEqual(q,ivec2(size-1))))return false;
    int j=(layer*size+q.y)*size+q.x;
    uint farthest=0u;
    for(int y=-1;y<=1;y++){
        int i=j+y*size;
        farthest=max(farthest,max(geFarDepth[i-1],max(geFarDepth[i],geFarDepth[i+1])));
    }
    // Every residual must stay positive even at the maximum slope.
    // The extra clearance excludes the original contact exceptions.
    return p.z-uintBitsToFloat(farthest)>14.*texel*dot(abs(gradient),vec2(1.))+3.*clearance+1.e-5;
}
#endif
float geCascadeVisibility(sampler2DArray page, uint owner, int layer)
{
    mat4 matrix=geOwnerCascades[int(owner)*5+layer];
    vec4 settings=geOwnerFilters[owner];
#ifdef GE_PROFILE_POINT_SUN
    vec3 receiverPoint=fs_in.FragPos;
#else
    bool finiteSun=settings.x>=1.5 && settings.x!=3. && settings.y>0.;
#if defined(GENGINE_SURFACE_LIGHTING) || defined(GENGINE_SURFACE_MASK)
    vec3 receiverPoint=finiteSun ? interpolateAtSample(fs_in.FragPos,gl_SampleID) : fs_in.FragPos;
#else
    vec3 receiverPoint=finiteSun ? interpolateAtCentroid(fs_in.FragPos) : fs_in.FragPos;
#endif
#endif
    vec3 p=(matrix*vec4(receiverPoint,1)).xyz*.5+.5;
    if(any(lessThan(p,vec3(0))) || any(greaterThan(p,vec3(1))))return 1.0;
    float texel=settings.z;
    vec4 scale=geCascadeScales[int(owner)*5+layer];
    float cosine=clamp(dot(unitOr(fs_in.Normal,vec3(0,1,0)),geOwnerVectors[owner].xyz),0.,1.);
    float slope=sqrt(max(0.,1.-cosine*cosine))/max(cosine,.1);
    // Phase 33's receiver bias in normalized orthographic depth.
    float bias=max(4.*1.1920929e-7,scale.w*(.25+1.5*slope));
    float receiver=p.z-bias;
    // Pool pages have one mip. Select it explicitly on divergent receiver edges.
    vec3 at=vec3(p.xy,float(layer));
    if(settings.x==3.)return step(receiver,textureLod(page,at,0.).r);
    if(settings.x<1.5){
        if(all(greaterThan(p.xy,vec2(1.5*texel))) && all(lessThan(p.xy,vec2(1.-1.5*texel)))){
            // Four gathers cover the same nine depth comparisons as the reference PCF.
            vec2 origin=floor(p.xy/texel)*texel;
            vec4 a=step(vec4(receiver),textureGather(page,vec3(origin,float(layer))));
            vec4 b=step(vec4(receiver),textureGather(page,vec3(origin+vec2(texel,0),float(layer))));
            vec4 c=step(vec4(receiver),textureGather(page,vec3(origin+vec2(0,texel),float(layer))));
            vec4 d=step(vec4(receiver),textureGather(page,vec3(origin+texel,float(layer))));
            return (dot(a,vec4(1))+b.y+b.z+c.x+c.y+d.y)/9.;
        }
        float lit=0.;
        for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x)
            lit+=step(receiver,textureLod(page,at+vec3(vec2(x,y)*texel,0),0.0).r);
        return lit/9.;
    }
#ifdef GE_PROFILE_POINT_SUN
    // The only remaining case is ContactHardening with zero angular extent.
    return step(receiver,textureLod(page,at,0.).r);
#else
    float tangent=settings.y;
    if(tangent<=0.)return step(receiver,textureLod(page,at,0.0).r);
    // Finite directional source. Compare with the receiver at each sampled
    // depth texel centre. A slope allowance for an entire PCF kernel can
    // otherwise detach a nearby blocker even at the central sample.
    vec3 projected=(matrix*vec4(geSunPlane,0.)).xyz*.5;
    float toward=-projected.z*scale.z;
    if(toward < -tangent)return 0.;
    // Bound the slope only inside the sun's angular radius. A fixed
    // cosine clamp clips valid grazing planes into repeating shadow bands.
    float incidence=max(max(tangent,1.e-4),toward);
    vec2 gradient=projected.xy/(scale.xy*scale.xy*scale.z*incidence);
    float tolerance=max(8.*1.1920929e-7,scale.w*(.005+.002/incidence));
    p.z-=tolerance;
    // Orthographic z is affine. Convert the normalized depth difference to
    // metres before projecting a world-space penumbra into this cascade.
    float metresPerDepth=scale.z;
    vec2 uvPerMetre=scale.xy;
    vec2 search=min(vec2(12.*texel),max(p.z,0.)*metresPerDepth*tangent*uvPerMetre);
    float z0=textureLod(page,at,0.0).r;
    float centre=gePlaneDepth(p.xy,p,gradient,texel)-z0;
    // Reconstruct only a missing corner between two distinct sheets.
    // Require a full depth cell beyond the receiver's depth variation
    // across one texel. Otherwise a grazing receiver can look like a gap.
    float cellDepth=max(texel/uvPerMetre.x,texel/uvPerMetre.y)/metresPerDepth;
    float clearance=cellDepth+dot(abs(gradient),vec2(texel));
#ifdef GE_SUN_BOUNDS
    if(owner==0u && geSplits[5].w>0. && geEntirelyBlocked(layer,p,texel,gradient,clearance))return 0.;
#endif
    if(z0>p.z+clearance){
        vec2 f=fract(p.xy/texel-.5);
        vec2 inset=min(f,1.-f);
        // With three foreground corners, marching squares connects the
        // two edge midpoints. Test in unnormalised diagonal coordinates.
        float distanceToEdge=inset.x+inset.y-.5;
        if(distanceToEdge>0.){
            vec4 gap=vec4(p.z)-textureGather(page,at);
            vec4 blocked=vec4(greaterThan(gap,vec4(clearance)));
            float depth=max(max(gap.x,gap.y),max(gap.z,gap.w));
            vec2 disk=depth*metresPerDepth*tangent*uvPerMetre/texel;
            if(dot(blocked,vec4(1.))==3. && distanceToEdge>length(disk))return 0.;
        }
    }
    // At grazing angles an extrapolated receiver can pass in front of
    // another sheet. Require all four depths to be closer, consistent
    // with a single plane and enclosing the entire projected solar disk.
    if(centre<=0. && z0<p.z){
        vec4 d=textureGather(page,at);
        vec2 f=fract(p.xy/texel-.5);
        float gap=p.z-min(min(d.x,d.y),min(d.z,d.w));
        vec2 disk=gap*metresPerDepth*tangent*uvPerMetre;
        bool plane=abs(d.x+d.z-d.y-d.w)<=4.*tolerance;
        if(plane && all(lessThan(d,vec4(p.z))) && all(lessThan(disk,min(f,1.-f)*texel)))return 0.;
    }
    float total=max(centre,0.),count=centre>0. ? 1. : 0.;
    for(int i=1;i<int(geSplits[2].w);++i){
        vec2 uv=p.xy+geShadowDisk[i]*search;
        float gap=gePlaneDepth(uv,p,gradient,texel)-textureLod(page,vec3(uv,at.z),0.0).r;
        if(gap>0.){total+=gap;count+=1.;}
    }
    if(count==0.)return 1.;
    // A distant search hit must not enlarge the penumbra beyond the
    // separation of a closer blocker on the centre ray.
    float separation=centre>0. ? min(centre,total/count) : total/count;
    vec2 radius=min(vec2(12.*texel),separation*metresPerDepth*tangent*uvPerMetre);
    vec2 cell=fract(p.xy/texel);
    float r=max(radius.x,radius.y)/texel;
    // A nearby curved receiver can be slightly in front of its own
    // extrapolated triangle. Require continuous depth and an unblocked
    // interpolation at the evaluation point. Never raise the general bias.
    if(centre>0. && centre<.25*cellDepth){
        vec4 gaps=geReceiverGaps(page,at,p,gradient,texel);
        if(all(lessThan(gaps,vec4(.5*cellDepth))) && all(greaterThan(gaps,vec4(-.5*clearance)))
           && geBilinear(gaps,fract(cell-.5))<=0.)return 1.;
    }
    if(separation>2.*clearance && r>0. && r<.5){
        float contour=geContourSample(page,at,cell,texel,z0+centre,gradient,clearance,r);
        if(contour>=0.)return contour;
    }
    if(all(lessThan(radius,min(cell,1.-cell)*texel)))return step(centre,0.);
    float blend=smoothstep(1.,2.,min(radius.x,radius.y)/texel);
    float lit=0.;
#if defined(GENGINE_SURFACE_LIGHTING) || defined(GENGINE_SURFACE_MASK)
    // Pair opposite azimuths on equal-area annuli. This keeps the first
    // moment centered and the pattern stable in shadow space.
    const vec2 pairs[16]=vec2[16](
    vec2(0.176776695, 0.000000000),
    vec2(-0.110954197, 0.285375483),
    vec2(-0.291470641, -0.267010983),
    vec2(0.419431759, -0.206946852),
    vec2(0.046364492, 0.528299474),
    vec2(-0.562934669, -0.163873606),
    vec2(0.387805203, -0.505823215),
    vec2(0.355457334, 0.585149625),
    vec2(-0.717727120, 0.126955822),
    vec2(0.149866317, -0.755837342),
    vec2(0.683519910, 0.434799417),
    vec2(-0.683322866, 0.501816561),
    vec2(-0.229459956, -0.853579597),
    vec2(0.913186778, 0.099196310),
    vec2(-0.438770415, 0.844825735),
    vec2(-0.649713502, -0.739339141));
    if(blend<=0.){
        for(int i=0;i<16;++i){
            vec2 d=pairs[i]*radius;
            lit+=geDiskSample(page,vec3(p.xy+d,at.z),p,gradient,texel,0.);
            lit+=geDiskSample(page,vec3(p.xy-d,at.z),p,gradient,texel,0.);
        }
    }else{
        for(int i=0;i<16;++i){
            vec2 d=pairs[i]*radius;
            lit+=geDiskSample(page,vec3(p.xy+d,at.z),p,gradient,texel,blend);
            lit+=geDiskSample(page,vec3(p.xy-d,at.z),p,gradient,texel,blend);
        }
    }
    return lit/32.;
#else
    for(int i=0;i<int(geSplits[3].w);++i){
        vec2 uv=p.xy+geShadowDisk[i]*radius;
        lit+=geDiskSample(page,vec3(uv,at.z),p,gradient,texel,blend);
    }
    return lit/12.;
#endif
#endif
}

float geDirectionalVisibility(sampler2DArray page,uint owner)
{
    float depth=-(u_view*vec4(fs_in.FragPos,1.)).z;
    int layer=0;
    while(layer<4 && depth>=geSplits[layer].x)++layer;
    float blend = 0.0;
    if (layer < 4) {
        float nearDepth = layer == 0 ? geSplits[1].w : geSplits[layer-1].x;
        float end = geSplits[layer].x;
        blend = smoothstep(mix(nearDepth, end, .9), end, depth);
    }
    float visibility = 1.0;
    int last = layer + int(blend > 0.0);
    for (int sampleLayer = layer; sampleLayer <= last; ++sampleLayer) {
        float value = geCascadeVisibility(page, owner, sampleLayer);
        visibility = sampleLayer == layer ? value : mix(visibility, value, blend);
    }
    return visibility;
}

float gePointVisibility(samplerCubeArray page,uint owner)
{
    vec3 delta=fs_in.FragPos-geOwnerVectors[owner].xyz;
    float dist=length(delta);
    if(dist<=1e-6)return 1.;
    vec3 ray=delta/dist;
    vec4 settings=geOwnerFilters[owner];
    float worldTexel=2.*max(max(abs(delta.x),abs(delta.y)),abs(delta.z))*settings.z;
    float cosine=clamp(dot(unitOr(fs_in.Normal,vec3(0,1,0)),-ray),0.,1.);
    float slope=sqrt(max(0.,1.-cosine*cosine))/max(cosine,.05);
    float receiver=(dist-worldTexel*(1.2+4.5*slope))/settings.w;
    float lit=0.;
    if(settings.x==3.)return step(receiver,textureLod(page,vec4(delta,0),0.).r);
    if(settings.x<.5){
        for(int i=0;i<20;++i)lit+=step(receiver,textureLod(page,vec4(delta+gridSamplingDisk[i]*(1.5*worldTexel),0),0.0).r);
        return lit/20.;
    }
    // Offset in 3D ray space so every tap may cross into its adjacent face.
    float radius;
#ifndef PROFILE_SHADOW_RECEIVER
    int taps;
#endif
    vec3 right,up;
#ifndef PROFILE_SHADOW_RECEIVER
    if(settings.x==2.){
        if(settings.y<=0.)return step(receiver,textureLod(page,vec4(delta,0),0.).r);
        // A direction-space disk crosses cube faces without remapping taps to
        // the original face. The only basis pole is away from the face seams.
        float a=1./max(1.+ray.z,1e-7);
        right=ray.z<-.999999?vec3(0,-1,0):vec3(1.-ray.x*ray.x*a,-ray.x*ray.y*a,-ray.x);
        up=cross(ray,right);
        float nearZ=max(geOwnerVectors[owner].w,1e-6);
        float search=min(12.*worldTexel,settings.y*max(dist-nearZ,0.)/nearZ);
        float sum=0.;int count=0;
        for(int i=0;i<int(geSplits[2].w);++i){
            vec3 d=delta+search*(geShadowDisk[i].x*right+geShadowDisk[i].y*up);
            float z=textureLod(page,vec4(d,0),0.).r;
            if(z<receiver){sum+=z*settings.w;++count;}
        }
        if(count==0)return step(receiver,textureLod(page,vec4(delta,0),0.).r);
        float blocker=max(sum/float(count),nearZ);
        radius=min(12.*worldTexel,settings.y*max(dist-blocker,0.)/blocker);
        taps=int(geSplits[3].w);
    }else
#endif
    {
        vec3 axis=abs(ray.y)<.9?vec3(0,1,0):vec3(1,0,0);
        right=normalize(cross(ray,axis));up=cross(ray,right);
        radius=min(settings.y,6.*worldTexel);
        for(int i=0;i<8;++i){
            vec3 d=delta+radius*(geShadowDisk[i].x*right+geShadowDisk[i].y*up);
            lit+=step(receiver,textureLod(page,vec4(d,0),0.).r);
        }
        return lit/8.;
    }
#ifndef PROFILE_SHADOW_RECEIVER
    for(int i=0;i<taps;++i){
        vec3 d=delta+radius*(geShadowDisk[i].x*right+geShadowDisk[i].y*up);
        lit+=step(receiver,textureLod(page,vec4(d,0),0.0).r);
    }
    return lit/float(taps);
#endif
}

bool geOutsideSpot(vec2 uv)
{
    return any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)));
}

float geSpotVisibility(sampler2DArray page, uint slot)
{
    GEngineSpotOwner owner = geSpotOwners[slot];
    vec4 clip = owner.matrix * vec4(fs_in.FragPos, 1.0);
    if (clip.w <= 0.0) return 1.0;
    vec3 p = clip.xyz / clip.w * 0.5 + 0.5;
    if (geOutsideSpot(p.xy) || p.z < 0.0 || p.z > 1.0) return 1.0;
    float layer = float(owner.page.y);
    float receiver = p.z - owner.filterSettings.z;
    float mode = owner.filterSettings.x;
    float emitter = owner.filterSettings.y;
    float texel = owner.projection.w;
    if (mode == 3.0 || (mode == 2.0 && emitter <= 0.0))
        return step(receiver, textureLod(page, vec3(p.xy, layer), 0.0).r);
    if (mode < 1.5) {
        int radius = int(owner.filterSettings.w);
        float lit = 0.0;
        for (int y = -radius; y <= radius; ++y)
            for (int x = -radius; x <= radius; ++x) {
                vec2 uv = p.xy + vec2(x, y) * texel;
                lit += geOutsideSpot(uv) ? 1.0 : step(receiver, textureLod(page, vec3(uv, layer), 0.0).r);
            }
        return lit / float(owner.page.w);
    }
    float nearZ = owner.projection.x, farZ = owner.projection.y;
    float uvPerMetre = owner.projection.z / clip.w;
    float search = min(12.0 * texel, uvPerMetre * (emitter * max(clip.w - nearZ, 0.0) / nearZ));
    float sum = 0.0, count = 0.0;
    for (int i = 0; i < int(geSplits[2].w); ++i) {
        vec2 uv = p.xy + geShadowDisk[i] * search;
        if (any(lessThan(uv, vec2(0))) || any(greaterThanEqual(uv, vec2(1)))) continue;
        float z = textureLod(page, vec3((floor(uv / texel) + 0.5) * texel, layer), 0.0).r;
        if (z < receiver) {
            sum += nearZ / max(1.0 - z * (1.0 - nearZ / farZ), nearZ / farZ);
            count += 1.0;
        }
    }
    if (count == 0.0) return step(receiver, textureLod(page, vec3(p.xy, layer), 0.0).r);
    float blocker = sum / count;
    float radius = min(12.0 * texel, uvPerMetre * (emitter * max(clip.w - blocker, 0.0) / max(blocker, nearZ)));
    float lit = 0.0;
    for (int i = 0; i < int(geSplits[3].w); ++i) {
        vec2 uv = p.xy + geShadowDisk[i] * radius;
        lit += geOutsideSpot(uv) ? 1.0 : step(receiver, textureLod(page, vec3(uv, layer), 0.0).r);
    }
    return lit / 12.0;
}

flat in uint geSurfaceLayers;
vec4 geSurfaceShadow = vec4(1.0);
// Five bits hold every possible count of blocked taps (largest kernel is 5x5).
// All-lit receivers skip the per-light lookup altogether.
uint geSpotBlocked=0u;

bool geCanShadowSurface(uint owner, bool directional, vec3 normal)
{
    if (geShadowOwners[owner] == 0xffffffffu) return false;
    if (geSplits[0].z == 0.0) return true;
    if ((geOwnerLayers[owner] & geSurfaceLayers) == 0u) return false;
    if (directional) return dot(normal, geOwnerVectors[owner].xyz) > 0.0;
    vec3 delta = geOwnerVectors[owner].xyz - fs_in.FragPos;
    float distance = length(delta);
    return distance > 0.0001 && distance < geOwnerFilters[owner].w && dot(normal, delta / distance) > 0.0;
}

void gePrepareSpotShadows(vec3 normal)
{
    for(uint slot=0u;slot<uint(geSplits[0].w);++slot){
        uvec4 entry=geSpotOwners[slot].page;
        GEngineLight light=geReceiverLight(entry.z);
        vec3 delta=light.positionRange.xyz-fs_in.FragPos;
        float distance=length(delta);
        if((geSplits[0].z!=0. && (geSurfaceLayers&light.meta.y)==0u) ||
            distance<=.0001 || distance>=light.positionRange.w || dot(normal,delta)<=0. ||
            dot(-delta,light.directionOuterCos.xyz)<distance*light.directionOuterCos.w)continue;
        float v=geSpotVisibility(geSpotPages[entry.x],slot);
        geSpotBlocked|=uint(round((1.-v)*float(entry.w)))<<(slot*5u);
    }
}
void gePrepareSurfaceShadows(vec3 normal)
{
    if (geSplits[1].z == 0.0 || !geReceiveShadows) return;
#if defined(GENGINE_SHARED_OPAQUE_MATERIAL) && !defined(PROFILE_SHADOW_RECEIVER)
    // Share the full cascade kernel across the admitted directional owners.
    uint directions = geShadowOwners.y != 0xffffffffu ? 2u : uint(geShadowOwners.x != 0xffffffffu);
    for (uint slot = 0u; slot < directions; ++slot)
        if (geCanShadowSurface(slot, true, normal))
            geSurfaceShadow[slot] = geDirectionalVisibility(geSunPages[slot], slot);
#else
    if (geCanShadowSurface(0u, true, normal))
        geSurfaceShadow.x = geDirectionalVisibility(geSunPages[0], 0u);
    if (geCanShadowSurface(1u, true, normal))
        geSurfaceShadow.y = geDirectionalVisibility(geSunPages[1], 1u);
#endif
    // Each slot selects its radial page and its own projection settings.
    uint pointCount = geShadowOwners.w != 0xffffffffu ? 2u : uint(geShadowOwners.z != 0xffffffffu);
    for (uint slot = 0u; slot < pointCount; ++slot) {
        uint owner = 2u + slot;
        if (geCanShadowSurface(owner, false, normal))
            geSurfaceShadow[owner] = gePointVisibility(gePointPages[slot], owner);
    }
#ifndef PROFILE_SHADOW_RECEIVER
    if(geSplits[0].w>0.)
        gePrepareSpotShadows(normal);
#endif
}
#endif

// Resolve primary shadow bindings once per fragment, outside the per-light BRDF.
vec3 primaryVisibility = vec3(1.0);
void preparePrimaryShadows(vec3 normal)
{
#ifndef PROFILE_SHADOW_RECEIVER
    if ((!frameLights || frameDirectionalShadows) && dot(normal,lightDir)>0.0)
        primaryVisibility.x = 1.0 - CascadeShadowCalculation(fs_in.FragPos);
    if ((!frameLights || framePointShadows) && dot(normal, lightPos-fs_in.FragPos)>0.0)
        primaryVisibility.y = 1.0 - ShadowCalculation(fs_in.FragPos);
#endif
    if (frameSpotShadows) {
        vec3 delta=spotPosition-fs_in.FragPos;
        float dist=length(delta);
        if (dist>0.0001 && dist<spotRange && dot(normal,delta)>0.0 &&
            dot(-delta/dist,spotDirection)>=spotOuterCos)
            primaryVisibility.z=SpotVisibility(fs_in.FragPos);
    }
}
float directVisibility(uint kind, bool primaryOwner, uint ordinal)
{
#ifdef GENGINE_VIEW_LIGHTS
    // Independent records use their view ordinal. Legacy submissions leave all
    // four ordinals invalid and use the original single-owner visibility below.
    if (kind < 2u) {
        uvec2 owners = kind == 0u ? geShadowOwners.xy : geShadowOwners.zw;
        vec2 visibility = kind == 0u ? geSurfaceShadow.xy : geSurfaceShadow.zw;
        if (ordinal == owners.x) return visibility.x;
        if (ordinal == owners.y) return visibility.y;
    }
#ifndef PROFILE_SHADOW_RECEIVER
    else if(geSpotBlocked!=0u){
        uint bits=geSpotLookup[ordinal/32u][(ordinal/8u)%4u];
        uint index=(bits>>((ordinal%8u)*4u))&15u;
        if(index!=0u){
            uint slot=index-1u,samples=geSpotOwners[slot].page.w;
            uint blocked=(geSpotBlocked>>(5u*slot))&31u;
            return float(samples-blocked)/float(samples);
        }
    }
#endif
#endif
    return primaryOwner ? primaryVisibility[kind] : 1.0;
}

vec3 localDirect(DirectSurface s, uint kind, vec3 position, float range, vec3 direction,
                 float innerCos, float outerCos, vec3 radiance, vec2 shape,
                 uint angularMode, bool finiteWindow, bool shadowOwner, uint ordinal, bool castsShadow)
{
    vec3 delta = position - fs_in.FragPos;
    float d = length(delta);
    bool spot = kind == 2u;
    if (d <= (spot ? 0.0001 : 0.0) || ((finiteWindow || spot) && d >= range)) return vec3(0);
    vec3 L = delta / d;
    if (dot(s.N, L) <= 0.0) return vec3(0);
    float cone = spot ? dot(-L, direction) : 0.0;
    if (spot && cone < outerCos) return vec3(0);
    float relative = (finiteWindow || spot) ? d / range : 0.0;
    float weight = spot ? spotWeight(cone, innerCos, outerCos, relative,
                                     shape, angularMode, finiteWindow)
                        : finiteRangeWindow(relative, shape);
    if (weight <= 0.0) return vec3(0);
    float visibility = castsShadow ? directVisibility(kind, shadowOwner, ordinal) : 1.0;
    if (visibility == 0.0) return vec3(0);
    return directBRDF(s, L) * radiance * ((80.0 / d) * weight * visibility);
}

#ifdef GENGINE_VIEW_LIGHTS
vec3 viewLocal(DirectSurface s, uint index)
{
    GEngineLight light = geReceiverLight(index);
    if (geSplits[0].z != 0.0 && (geSurfaceLayers & light.meta.y) == 0u) return vec3(0);
    uint kind = light.meta.x & 255u;
    uint distanceMode = (light.meta.x >> 16u) & 255u;
    vec2 shape = vec2(float(distanceMode), distanceMode == 0u ? 2.0 : 1.0 / (1.0 - uintBitsToFloat(light.meta.z)));
    bool owner = kind == 1u ? index == GE_VIEW_COUNTS.x : index == uint(geSplits[0].y);
    return localDirect(s, kind, light.positionRange.xyz, light.positionRange.w, light.directionOuterCos.xyz,
        light.radianceInnerCos.w, light.directionOuterCos.w, light.radianceInnerCos.xyz,
        shape, light.meta.x >> 24u, geSplits[5].y != 0.0, owner, index, (light.meta.x & 256u) != 0u);
}

vec3 viewDirect(DirectSurface s)
{
    vec3 sum = vec3(0);
    uint dirs = GE_VIEW_COUNTS.x;
    for (uint i = 0u; i < dirs; ++i) {
        GEngineLight light = geReceiverLight(i);
        vec3 L = -light.directionOuterCos.xyz;
        if ((geSplits[0].z == 0.0 || (geSurfaceLayers & light.meta.y) != 0u) && dot(s.N, L) > 0.0) {
            float visibility = (light.meta.x & 256u) != 0u ? directVisibility(0u, i == 0u, i) : 1.0;
            if (visibility != 0.0) sum += directBRDF(s, L) * light.radianceInnerCos.xyz * visibility;
        }
    }
    uint words = GE_VIEW_COUNTS.w;
    uint firstWord = 0u;
    uint depthWord = 0u;
    if (words != 0u) {
        uvec2 pixel = uvec2(gl_FragCoord.xy) - geLightViewport.xy;
        if (any(greaterThanEqual(pixel, geLightViewport.zw))) return sum;
        uvec2 tile = pixel / 16u;
        firstWord = (tile.y * GE_VIEW_COUNTS.z + tile.x) * words;
        if (geSplits[5].z > 0.0) {
            float distance = -(geView * vec4(fs_in.FragPos,1.0)).z;
            uint slice = min((floatBitsToUint(max(distance,0.0625)) >> 21u)-492u,63u);
            depthWord = uint(geSplits[5].z) + slice*words;
        }
    }
    // Sparse views have at most eight local lights. The implicit first word
    // enumerates them in the same order as each stored tile mask.
    uint sparseMask = (1u << (GE_VIEW_COUNTS.y & 31u)) - 1u;
    for (uint w = 0u; w < max(1u,words); ++w) {
        uint bits = words == 0u ? sparseMask : geTileMasks[firstWord+w];
        if (depthWord != 0u) bits &= geTileMasks[depthWord+w];
        while (bits != 0u) {
            uint index = dirs + 32u*w + uint(findLSB(bits));
            sum += viewLocal(s,index);
            bits &= bits - 1u;
        }
    }
    return sum;
}
#endif

vec3 uniformDirect(DirectSurface s)
{
    vec3 sum = vec3(0);
    if ((!frameLights || frameDirectional) && dot(s.N, lightDir) > 0.0)
        sum += directBRDF(s, lightDir) * directionallightColor * directVisibility(0u, true, 0u);
    // Both punctual uniforms use the same BRDF. The mask retains Point-before-Spot
    // accumulation in single-light and packed views without duplicating that kernel.
    uint punctual = uint(!frameLights || framePoint) | (uint(frameLights && frameSpot) << 1u);
    uint spotOrdinal=0u;
#ifdef GENGINE_VIEW_LIGHTS
    spotOrdinal=uint(geSplits[0].y);
#endif
    while (punctual != 0u) {
        bool spot = (punctual & 1u) == 0u;
        sum += localDirect(s, spot ? 2u : 1u, spot ? spotPosition : lightPos,
            spot ? spotRange : pointShadowfarPlane, spot ? spotDirection : vec3(0),
            spot ? spotInnerCos : 0.0, spot ? spotOuterCos : 0.0,
            spot ? spotColor : pointlightColor, spot ? GENGINE_SPOT_FALLOFF : GENGINE_POINT_FALLOFF,
            spot ? uint(GENGINE_ANGULAR_FALLOFF) : 0u,
            spot ? GENGINE_PUNCTUAL_INV_RANGES.y > 0.0 : GENGINE_PUNCTUAL_INV_RANGES.x > 0.0,
            true, spot ? spotOrdinal : uint(frameDirectional), true);
        punctual &= punctual - 1u;
    }
    return sum;
}

#else
#define GENGINE_MESH_LIGHTS 1
#define GENGINE_MESH_REFLECTIONS 1
struct DirectSurface {vec3 N,V,F0,diffuse;float alphaSquared;};
vec3 geSunPlane;
#endif

// Opaque and cutout materials write the same per-sample record. These
// declarations are absent from all non-reflecting and non-mesh programs.
#if defined(GENGINE_MESH_REFLECTIONS) || defined(GENGINE_MESH_COMPUTE)
#ifdef GENGINE_MESH_COMPUTE
layout(local_size_x=8,local_size_y=8) in;
layout(binding=0,rgba16f) writeonly uniform image2DMS meResult;
layout(binding=1,rgba32f) uniform image2DMSArray meSamples;
layout(location=0) uniform int meTileOrigin;
ivec2 meLocal;
int meLane;
#else
layout(location=1) out uint meVisible;
layout(binding=0,r32ui) readonly uniform uimage2DMS meWinners;
layout(binding=1,rgba32f) writeonly uniform image2DMSArray meSamples;
// Zero is ordinary forward shading. Negative records the primitive.
// Positive shades the indicated region without changing the viewport.
uniform int meTile;
#endif
#endif

#ifdef GENGINE_MESH_LIGHTS
// Mesh emitters use the same primitive ownership as the spatial GELM.
// Each oriented face has its own reconstruction, including masked sheets.
layout(std430,binding=9) readonly buffer SurfaceGeometry {uint meGeometry[];};
layout(std430,binding=10) readonly buffer SurfaceLight {uint meTransport[];};
vec3 meVector(uint k) {
    return uintBitsToFloat(uvec3(meGeometry[k],meGeometry[k+1u],meGeometry[k+2u]));
}
vec3 meRadiance(uint v) {
    // The file stores linear RGB9E5 in units of 1/256.
    return vec3((uvec3(v)>>uvec3(0,9,18))&511u)*exp2(float(v>>27u)-32.);
}
struct MeshStencil {uvec4 site; vec4 weight;};

// Only a verified VDC3 upload may set this flag. All file layouts,
// including the original six-pass representation, use the two-word column.
bool mePackedLists(){return (meGeometry[11]&0x80000000u)!=0u;}
uint meColumnStride(){return mePackedLists()?1u:2u;}
uint meColumnRows(uint k){
    return meGeometry[k+1u]-(mePackedLists()?meGeometry[k]:0u)-1u;
}
void meColumn(uint k,float y,float height,out uvec2 ids,out vec2 weights) {
    uint first=meGeometry[k],n=meColumnRows(k);
    float t=clamp(y/max(height,1.e-9),0.,1.)*float(n);
    uint j=min(uint(t),n);
    ids=first+uvec2(j,min(j+1u,n));
    weights=vec2(1.-fract(t),fract(t));
}
float meHeight(float x,float peak,float n){
    return clamp(x<peak ? x/max(peak,1.e-12) : (n-x)/max(n-peak,1.e-12),0.,1.);
}
MeshStencil meStencil(uint side,vec3 p){
    uint word=meGeometry[16u+side];
    if((word>>31u)==0u)return MeshStencil(uvec4(word),vec4(1,0,0,0));
    uint k=meGeometry[12]+12u*(word&0x7fffffffu);
    vec3 d=p-meVector(k);
    uint n=meGeometry[k+11u];
    float x=clamp(dot(meVector(k+3u),d),0.,float(n));
    float y=dot(meVector(k+6u),d);
    float peak=uintBitsToFloat(meGeometry[k+9u]);
    uint j=min(uint(x),n-1u);
    uint stride=meColumnStride();
    uint c=meGeometry[13]+stride*(meGeometry[k+10u]+j);
    MeshStencil s;
    meColumn(c,y,meHeight(float(j),peak,float(n)),s.site.xy,s.weight.xy);
    meColumn(c+stride,y,meHeight(float(j+1u),peak,float(n)),s.site.zw,s.weight.zw);
    float f=x-float(j);
    s.weight*=vec4(1.-f,1.-f,f,f);
    return s;
}

// Optional delta dictionary and fine contact tiles occupy the end of
// the geometry buffer. An empty directory preserves the original layout.
uint meDictionary(){
    uint k=meGeometry[14]+8u*meGeometry[8];
    if(k>=meGeometry[10])return 0u;
    uint tag=meGeometry[k];
    return tag==0x31434456u || tag==0x32434456u || tag==0x33434456u ? k+1u : 0u;
}
uint meCodes(uint book){
    if(book==0u)return 0u;
    uint maximum=meGeometry[book-1u]==0x31434456u ? 256u : 255u;
    return maximum-min(maximum,meGeometry[8]);
}
uint meByte(uint offset){
    return (meTransport[meGeometry[15]+(offset>>2u)]>>((offset&3u)*8u))&255u;
}
float meContact(uint side,vec3 p,uint book,out MeshStencil tile){
    uint start=book!=0u ? book+meCodes(book) : meGeometry[14]+8u*meGeometry[8];
    uint face=meGeometry[16u+side];
    if(start==meGeometry[10] || (face>>31u)==0u)return 0.;
    uint patchId=face&0x7fffffffu;
    uint lo=meGeometry[start+4u+patchId],end=meGeometry[start+5u+patchId];
    if(lo==end)return 0.;
    uint k=meGeometry[12]+12u*patchId;
    vec3 d=p-meVector(k);
    vec2 uv=vec2(dot(d,normalize(meVector(k+3u))),dot(d,normalize(meVector(k+6u))));
    uv=max(uv/uintBitsToFloat(meGeometry[start+2u]),vec2(0.));
    if(!all(lessThan(uv,vec2(65536.))))return 0.;
    uint key=uint(uv.x)|(uint(uv.y)<<16u);
    uint first=start+5u+meGeometry[9],hi=end;
    while(lo<hi){
        uint mid=(lo+hi)>>1u;
        if(meGeometry[first+2u*mid]<key)lo=mid+1u;
        else hi=mid;
    }
    if(lo==end || meGeometry[first+2u*lo]!=key)return 0.;
    uint n=meGeometry[start+3u],w=n+1u,mask=meGeometry[first+2u*lo+1u];
    vec2 f=fract(uv)*float(n),b=fract(f),a=1.-b;
    uvec2 cell=min(uvec2(f),uvec2(n-1u));
    uint i=meGeometry[start+1u]+lo*w*w+cell.x+cell.y*w;
    tile.site=i+uvec4(0u,1u,w,w+1u);
    tile.weight=vec4(a.x*a.y,b.x*a.y,a.x*b.y,b.x*b.y);
    // The base remains valid everywhere. Blend into it over two grid
    // intervals at open edges, including the corners of concave regions.
    uvec2 q=uvec2(greaterThan(2.*f,vec2(n)));
    vec2 edge=smoothstep(vec2(0.),vec2(2.),min(f,float(n)-f));
    float t=(mask&(1u<<q.x))!=0u ? 1. : edge.x;
    if((mask&(4u<<q.y))==0u)t*=edge.y;
    if((mask&(16u<<(q.x+2u*q.y)))==0u)t*=1.-(1.-edge.x)*(1.-edge.y);
    return t;
}
MeshStencil meSurface(uint side,vec3 p,uint book,out MeshStencil tile,out bool overlap){
    float f=meContact(side,p,book,tile);
    overlap=f>0. && f<1.;
    if(f>=1.)return tile;
    MeshStencil base=meStencil(side,p);
    if(overlap){
        tile.weight*=f;
        base.weight*=1.-f;
    }
    return base;
}

#ifdef GENGINE_MESH_REFLECTIONS
layout(std430,binding=11) readonly buffer SurfaceRegions {uint meScene[];};
vec3 mePoint(uint k) {
    return uintBitsToFloat(uvec3(meScene[k],meScene[k+1u],meScene[k+2u]));
}
// Off-screen diffuse radiance in the reflection direction. Escape links
// are strictly increasing and authenticated by the file reader.
// Re-test a previous hit for an initial search distance. A hint is
// never accepted as a hit. The original traversal applies sidedness,
// cutouts and tie ordering. If the estimate excluded everything, run
// once more from the root with an unrestricted distance.
float meEstimateLimit(uint face,vec3 p,vec3 r){
    if(face==0u)return 1.e30;
    vec3 e=mePoint(face+3u),g=mePoint(face+6u),d=p-mePoint(face);
    vec3 h=cross(r,g),q=cross(d,e);
    float det=dot(e,h);
    if(abs(det)<1.e-12)return 1.e30;
    float u=dot(d,h)/det,v=dot(r,q)/det,t=dot(g,q)/det;
    if(u<0. || v<0. || u+v>1. || t<=0.)return 1.e30;
    return min(1.e30,t+1.e-4*max(t,1.));
}
vec3 meReflection(uint owner,vec3 p,vec3 r,bool includeEmitters,out bool emitter,inout uint hint){
    emitter=false;
    vec3 inv=1./mix(r,vec3(1.e-15),lessThan(abs(r),vec3(1.e-15)));
    float distanceToHit=meEstimateLimit(hint,p,r);
    uint nearest=0xffffffffu;
    uint nodes=meScene[1],triangles=4u+8u*nodes;
    for(;;){
        uint i=0u;
        while(i<nodes){
            uint k=4u+8u*i;
            vec3 a=(mePoint(k)-p)*inv,b=(mePoint(k+3u)-p)*inv;
            vec3 lo=min(a,b),hi=max(a,b);
            if(max(max(0.,lo.z),max(lo.x,lo.y))>min(min(distanceToHit,hi.z),min(hi.x,hi.y))){
                i=meScene[k+6u];continue;
            }
            ++i;
            uint leaf=meScene[k+7u];
            uint j=triangles+12u*(leaf&0xfffffffu);
            for(uint f=0u;f<(leaf>>28u);++f,j+=12u){
                uint tag=meScene[j+9u],side=tag&0x3fffffffu;
                if(side==owner || ((tag>>31u)!=0u && side+1u==owner))continue;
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
                if(t<=0. || t>=distanceToHit)continue;
                if((tag>>31u)!=0u){
                    uvec2 cell=min(uvec2(8.*vec2(u,v)),uvec2(7u));
                    uint bit=8u*cell.y+cell.x;
                    if((meScene[j+10u+(bit>>5u)]&(1u<<(bit&31u)))==0u)continue;
                }
                distanceToHit=t;
                hint=j;
                nearest=side+uint(det<0.);
                emitter=(tag&0x40000000u)!=0u;
            }
        }
        if(nearest!=0xffffffffu)break;
        if(distanceToHit>=1.e30)return vec3(0.);
        distanceToHit=1.e30;
    }
    MeshStencil tile;
    bool overlap;
    // The glossy branch already integrates finite emitters directly.
    // Preserve the hit and next-ray bound, skipping its radiance lookup.
    if(emitter && !includeEmitters)return vec3(0.);
    MeshStencil s=meSurface(nearest,p+r*distanceToHit,meDictionary(),tile,overlap);
    uint offset=triangles+12u*meScene[2];
    vec3 color=vec3(0.);
    for(int j=0;j<4;++j)color+=meRadiance(meScene[offset+s.site[j]])*s.weight[j];
    if(overlap)for(int j=0;j<4;++j)color+=meRadiance(meScene[offset+tile.site[j]])*tile.weight[j];
    return color;
}
#endif

// In half-vector slopes u the GGX projected density is
// a^2 / (pi (a^2+|u|^2)^2). Green's theorem gives the edge integral
// cross(u,du) / (2 pi (a^2+|u|^2)). Evaluate each straight segment
// analytically. Homogeneous coordinates avoid an unstable divide by N.H.
float meEdge(vec3 A,vec3 B,vec3 N,float a2){
    float x=dot(N,cross(A,B)),a=dot(N,A),b=dot(N,B);
    vec3 d=B*a-A*b;
    float ordinate=sqrt(max(1.e-30,x*x+a2*dot(d,d)));
    return x/ordinate*atan(ordinate,dot(A,B)+(a2-1.)*a*b);
}

// Project onto the visible part of the cap. Keep the arc on the horizon
// rather than replacing the entire arc by one chord in slope space.
float meBoundary(DirectSurface s,vec3 L,float nl,float radius){
    const vec2 circle[16]=vec2[16](
        vec2(1,0),vec2(.92387953,.38268343),vec2(.70710678,.70710678),vec2(.38268343,.92387953),
        vec2(0,1),vec2(-.38268343,.92387953),vec2(-.70710678,.70710678),vec2(-.92387953,.38268343),
        vec2(-1,0),vec2(-.92387953,-.38268343),vec2(-.70710678,-.70710678),vec2(-.38268343,-.92387953),
        vec2(0,-1),vec2(.38268343,-.92387953),vec2(.70710678,-.70710678),vec2(.92387953,-.38268343));
    vec3 fallback=abs(L.z)<.8?vec3(0,0,1):vec3(0,1,0);
    vec3 T=unitOr(s.N-nl*L,normalize(cross(fallback,L))),B=cross(L,T);
    float k=sqrt(max(0.,1.-radius*radius));
    vec3 prev=L*k+radius*T;
    vec3 last=s.V+prev;
    float sum=0.;
    for(int i=1;i<=16;++i){
        vec2 axis=circle[i&15];
        vec3 l=L*k+radius*(axis.x*T+axis.y*B);
        float n=dot(l,s.N);
        float old=dot(prev,s.N);
        if((n<0.)!=(old<0.)){
            vec3 edge=s.V+unitOr(mix(prev,l,old/(old-n)),T);
            sum+=meEdge(last,edge,s.N,s.alphaSquared);
            last=edge;
        }
        vec3 at=s.V+(n>=0.?l:unitOr(l-n*s.N,T));
        sum+=meEdge(last,at,s.N,s.alphaSquared);
        last=at;prev=l;
    }
    return clamp(sum/(2.*PI),0.,1.);
}

float meVisibility(float nl,float nv,float a2){
    return .5/max(1.e-12,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
}
vec3 meFresnel(DirectSurface s,vec3 H){
    float f=1.-clamp(dot(s.V,H),0.,1.);
    return s.F0+(1.-s.F0)*(f*f*f*f*f);
}

// The measured visible aperture controls both the energy and the lobe.
// In the far-field limit use the differential GGX density, with a smooth
// transition to integration as the aperture resolves the specular peak.
vec3 meSource(DirectSurface s,vec3 p,uint id,float fraction,float specularWeight,uint correction,uint tint){
    uint k=meGeometry[14]+8u*id;
    vec3 delta=meVector(k)-p;
    float r=uintBitsToFloat(meGeometry[k+3u]);
    float d2=dot(delta,delta);
    if(d2<1.e-20 || fraction<=0.)return vec3(0.);
    vec3 L=delta*inversesqrt(d2);
    float ratio=r*r/max(r*r,d2);
    float extent=d2<=r*r ? 2. : ratio/(1.+sqrt(max(0.,1.-ratio)));
    // The measured, radiance-weighted vector is shorter for broad
    // apertures. Keep both length and direction. Offsets are expressed
    // in units of the enclosing cap's chord in world space.
    float concentration=1.;
    if(correction!=0u){
        vec3 v=L+sqrt(2.*extent)*unpackSnorm4x8(correction).xyz;
        concentration=min(1.,length(v));
        L=unitOr(v,L);
    }
    float nl=clamp(dot(s.N,L),-1.,1.);
    float cap=min(1.,extent*fraction);
    if(cap<=0.)return vec3(0.);
    float omega=2.*PI*cap;
    float sine=sqrt(cap*(2.-cap));
    if(nl<=-sine)return vec3(0.);
    // Average of the projected cosine. Away from the horizon this is
    // exactly the area of the ellipse. At the horizon integrate the
    // positive part of a disk, continuous through tangency.
    float mean=max(0.,nl);
    float shift=0.;
    if(nl<sine){
        float z=clamp(nl/sine,-1.,1.),h=sqrt(max(0.,1.-z*z));
        float arc=acos(-z)+z*h;
        shift=(2./3.)*sine*h*h*h;
        mean=max(0.,(nl*arc+shift)/PI);
        shift/=max(1.e-6,arc);
    }
    mean=correction!=0u ? concentration*max(0.,nl) : mean*(1.-.5*cap);
    vec3 H=unitOr(s.V+L,s.N);
    vec3 F=meFresnel(s,H);
    vec3 flux=(1.-F)*s.diffuse*(mean*omega);
    float nv=clamp(dot(s.N,s.V),0.,1.);
    if(specularWeight>0. && nv>0.){
        float a2=s.alphaSquared;
        vec3 R=reflect(-s.V,s.N);
        float gap=max(0.,2.-2.*dot(L,R));
        float scale=max(1.e-10,4.*a2*nv*nv+gap);
        float weight=max(1.-smoothstep(sine,2.*sine,nl),smoothstep(.01,.08,2.*cap/scale));
        vec3 spec=vec3(0.);
        if(weight<1.){
            vec3 ortho=cross(s.N,H);
            float nh=clamp(dot(s.N,H),0.,1.);
            float w=dot(ortho,ortho)+a2*nh*nh;
            float D=a2/(PI*w*w);
            spec=F*min(1.,mean*omega*D*meVisibility(nl,nv,a2));
        }
        if(weight>0.){
            // Equal projected area for the 16-gon, with no change in flux.
            float rad=min(1.,sine*1.01300156);
            float mass=meBoundary(s,L,nl,rad);
            // Evaluate the slowly varying Fresnel and masking terms toward
            // the reflection direction, confined to the source aperture.
            float f=min(sqrt(2.*cap/max(1.e-12,gap)),2.*cap/(2.*cap+4.*a2+max(0.,gap-2.*cap)));
            vec3 l=unitOr(mix(L,R,f),L);
            if(nl<sine)l=unitOr(l+max(0.,nl+shift-dot(s.N,l))*s.N,L);
            vec3 h=unitOr(l+s.V,s.N);
            float z=clamp(dot(s.N,l),0.,1.);
            float fac=4.*z*meVisibility(z,nv,a2)*max(0.,dot(s.V,h))/max(1.e-8,dot(s.N,h));
            spec=mix(spec,meFresnel(s,h)*min(1.,mass*fac),weight);
        }
        flux+=spec*specularWeight;
    }
    vec3 color=tint!=0u ? unpackUnorm4x8(tint).rgb : meVector(k+4u);
    return color*flux;
}

#ifdef GENGINE_MESH_REFLECTIONS
// Integrate a visible GGX distribution of secondary directions. Rotate
// between strata within a pixel. The sequence has no frame or screen seed.
vec3 meGlossyRay(DirectSurface s,uint owner,vec3 p,vec3 g) {
    float nv=clamp(dot(s.N,s.V),0.,1.);
    if(nv<=0.)return vec3(0.);
    float a=sqrt(s.alphaSquared);
    float root=sqrt(s.alphaSquared+(1.-s.alphaSquared)*nv*nv);
    vec3 stretched=(a*(s.V-s.N*nv)+s.N*nv)/root;
    vec3 axis=abs(s.N.z)<.8 ? vec3(0,0,1):vec3(1,0,0);
    vec3 x=unitOr(s.V-nv*s.N,normalize(cross(axis,s.N))),y=cross(s.N,x);
    vec3 sum=vec3(0.);
    // One deterministic spherical-cap quadrature across the MSAA samples.
    // The reflected first hit contributes diffuse radiance. The direct
    // angular integral handles emitters, including subpixel sources.
    // At 4x the golden-angle directions two steps apart differ by
    // about 20 degrees. Keep their previous faces as search bounds.
    uvec2 hints=uvec2(0);
    const int count=14;
#ifdef GENGINE_MESH_COMPUTE
    const int samples=4;
    int stratum=meLane;
#else
    int samples=max(1,gl_NumSamples);
    int stratum=gl_SampleID;
#endif
    for(int j=0;j<count;++j){
        float i=float(j*samples+stratum);
        float u=(i+.5)/float(samples*count);
        float phi=2.39996323*i;
        float z=1.-(1.+nv/root)*u;
        vec3 wi=z*s.N+sqrt(max(0.,1.-z*z))*(cos(phi)*x+sin(phi)*y);
        vec3 h=stretched+wi;
        h=unitOr(a*h+(1.-a)*dot(s.N,h)*s.N,s.N);
        vec3 l=reflect(-s.V,h);
        float nl=dot(l,s.N);
        if(nl<=0. || dot(l,g)<=0.)continue;
        // Smith G2 divided by the view G1 already included in the VNDF.
        float G=nl*(nv+root)/max(1.e-10,nl*root+nv*sqrt(s.alphaSquared+(1.-s.alphaSquared)*nl*nl));
        bool emitter;
        uint hint=hints[j&1];
        vec3 q=meReflection(owner,p,l,false,emitter,hint);
        hints[j&1]=hint;
        if(!emitter)sum+=q*meFresnel(s,h)*G;
    }
    return sum/float(count);
}
#endif

// Match only identical emitter records. Stencils keep separate sums in
// source order so visibility, directional offsets, and tint remain exact.
uint meFour(uint offset){
    uint k=meGeometry[15]+(offset>>2u);
    uint shift=(offset&3u)*8u;
    uint value=meTransport[k]>>shift;
    if(shift!=0u)value|=meTransport[k+1u]<<(32u-shift);
    return value;
}
struct MeshCursor {
    uint t,end,next,splitAt,resumeAt;
    uvec3 value;
};
void meAdvance(inout MeshCursor cursor,uint book,uint n,bool angular,bool colored) {
    uint t=cursor.t;
    if(t>=cursor.end){
        cursor.value=uvec3(0xffffffffu);
        return;
    }
    uint code=meByte(t++);
    // Packed sites alone reserve 223..254 for 4..11 literal bytes
    // within the previous KiB. No span contains another reference.
    if(cursor.splitAt==0u && code-223u<32u){
        uint token=code-223u;
        uint back=((token&3u)<<8u)|meByte(t);
        cursor.resumeAt=t+1u;
        t-=1u+back;
        cursor.splitAt=t+4u+(token>>2u);
        code=meByte(t++);
    }
    uint correction=0u,tint=0u;
    if(angular && code==255u){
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
    }
    uint pair;
    if(code<n)pair=meGeometry[book+code];
    else pair=(code-n)|(meByte(t++)<<8u);
    uint id=cursor.next+(pair&255u);
    cursor.next=id+1u;
    if(t==cursor.splitAt){
        t=cursor.resumeAt;
        cursor.splitAt=0u;
    }
    cursor.t=t;
    cursor.value=uvec3((id<<8u)|(pair>>8u),correction,tint);
}
MeshCursor meStart(uint site,float weight) {
    uint k=site*3u;
    uint address=meTransport[k];
    if(!mePackedLists() || weight<=0.)
        return MeshCursor(address,weight>0.?meTransport[k+3u]:0u,0u,~0u,0u,uvec3(0));
    uint t=address&0x7fffffffu,end=t+(meTransport[k+2u]>>24u);
    return MeshCursor(t,end,0u,t==address ? ~0u : 0u,0u,uvec3(0));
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

// Keep the narrow-lobe integration separate from the broad indirect
// response so each sample can be evaluated either here or in compute.
#ifdef GENGINE_MESH_REFLECTIONS
vec4 meSecondary(DirectSurface s,uint side,vec3 p,vec3 g,vec3 R,float roughness,float mirror){
    float blend=0.;
    vec3 spec=vec3(0.);
    if(roughness<.48 && mirror<1.){
        spec=meGlossyRay(s,side,p,g);
        blend=1.-smoothstep(.12,.48,roughness);
    }
    if(mirror>0.){
        // A nonzero mirror component implies roughness < .045, inside
        // the interval where the narrow lobe replaces the broad one.
        bool emitter;
        uint hint=0u;
        vec3 reflected=meReflection(side,p,R,true,emitter,hint);
        spec=mix(spec,reflected*meFresnel(s,s.N),mirror);
        blend=1.;
    }
    return vec4(spec,blend);
}
#endif

#ifdef GENGINE_MESH_COMPUTE
vec3 meEvaluate(DirectSurface s,vec3 p,float roughness,uint side) {
#else
vec3 meEvaluate(DirectSurface s,vec3 p,float roughness) {
    uint tri=geLightmapFirst+uint(gl_PrimitiveID);
    uint block=3u*(tri>>4u);
    uint bit=1u<<(2u*(tri&15u)+uint(!gl_FrontFacing));
    uint mask=geLightmapWords[block];
    if((mask&bit)==0u)return vec3(0.);
    uint side=geLightmapWords[block+2u]+uint(bitCount(mask&(bit-1u)))-3u*((meGeometry[3]+15u)/16u);
#endif
    uint book=meDictionary();
    MeshStencil tile;
    bool overlap;
    MeshStencil a=meSurface(side,p,book,tile,overlap);
    vec3 direct=vec3(0.),bounce=vec3(0.),broad=vec3(0.);
    vec3 R=reflect(-s.V,s.N);
    vec3 g=geSunPlane;
    float mirror=0.;
#ifdef GENGINE_MESH_REFLECTIONS
    // Zero roughness is a delta distribution. Below the minimum GGX
    // width, interpolate in slope space between the traced mirror and
    // the narrowest finite lobe. The same weight removes emitter energy
    // from the direct path so each light is integrated only once.
    if(dot(g,R)>0.)mirror=1.-smoothstep(0.,.045*.045,roughness*roughness);
#endif
    uint links=meGeometry[15];
    uint n=meCodes(book);
    uint formatTag=book==0u ? 0u : meGeometry[book-1u];
    bool colored=formatTag==0x33434456u;
    bool angular=colored || formatTag==0x32434456u;
    for(int tap=0;tap<(overlap?8:4);++tap){
        int j=tap&3;
        float weight=tap<4 ? a.weight[j] : tile.weight[j];
        if(weight<=0.)continue;
        uint k=3u*(tap<4 ? a.site[j] : tile.site[j]);
        vec3 q=meRadiance(meTransport[k+1u]);
        vec3 m=unpackSnorm4x8(meTransport[k+2u]).xyz;
        // First angular moment of cosine-weighted, multiply-scattered
        // incident light. Normalize about the measured face response.
        float alignment=dot(g,m);
        vec3 slope=m-g*alignment;
        bounce+=weight*q*max(0.,1.+2.*dot(slope,s.N));
        broad+=weight*q*max(0.,1.+2.*dot(slope,R));
        if(n>0u)continue;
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
    float f=1.-clamp(dot(s.N,s.V),0.,1.);
    vec3 F=s.F0+(max(vec3(1.-roughness),s.F0)-s.F0)*(f*f*f*f*f);
    vec3 spec=F*broad;
#ifdef GENGINE_MESH_REFLECTIONS
#ifdef GENGINE_MESH_COMPUTE
    vec4 secondary=imageLoad(meSamples,ivec3(meLocal,6),meLane);
#else
    vec4 secondary=meSecondary(s,side,p,g,R,roughness,mirror);
#endif
    spec=mix(spec,secondary.rgb,secondary.a);
#endif
    return direct+(1.-F)*s.diffuse*PI*bounce+spec;
}
#endif

void main()
{
#ifdef GENGINE_MESH_COMPUTE
    // x and y are physical pixel addresses. z covers every MSAA stratum.
    // A cleared position has no surface at this sample. Leave its original
    // color, depth and stencil unchanged.
    meLocal=ivec2(gl_GlobalInvocationID.xy);
    meLane=int(gl_GlobalInvocationID.z);
    ivec2 target=meLocal+ivec2(meTileOrigin,0);
    if(any(greaterThanEqual(meLocal,imageSize(meSamples).xy)) ||
       any(greaterThanEqual(target,imageSize(meResult))))return;
    vec4 point=imageLoad(meSamples,ivec3(meLocal,0),meLane);
    if(point.w==0.)return;
    vec4 light=imageLoad(meSamples,ivec3(meLocal,5),meLane);
    if(point.w<0.){
#ifndef GENGINE_REFLECTION_PASS
        imageStore(meResult,target,meLane,vec4(light.xyz,1.));
#endif
        return;
    }
    uint side=floatBitsToUint(point.w)-0x3f800000u;
    vec4 n=imageLoad(meSamples,ivec3(meLocal,1),meLane);
    vec4 v=imageLoad(meSamples,ivec3(meLocal,2),meLane);
    vec4 f=imageLoad(meSamples,ivec3(meLocal,3),meLane);
    vec4 d=imageLoad(meSamples,ivec3(meLocal,4),meLane);
    DirectSurface surface=DirectSurface(n.xyz,v.xyz,f.xyz,d.xyz,n.w);
    geSunPlane=vec3(f.w,d.w,light.w);
#ifdef GENGINE_REFLECTION_PASS
    vec3 R=reflect(-surface.V,surface.N);
    float mirror=dot(geSunPlane,R)>0. ? 1.-smoothstep(0.,.045*.045,v.w*v.w) : 0.;
    vec4 secondary=meSecondary(surface,side,point.xyz,geSunPlane,R,v.w,mirror);
    imageStore(meSamples,ivec3(meLocal,6),meLane,secondary);
#else
    vec3 color=meEvaluate(surface,point.xyz,v.w,side)+light.xyz;
    imageStore(meResult,target,meLane,vec4(clamp(color,0.,65504.),1.));
#endif
#else
#ifdef GENGINE_MESH_REFLECTIONS
    if(meTile<0){
        meVisible=geLightmapFirst+uint(gl_PrimitiveID)+1u;
        FragColor=vec4(0.);
        return;
    }
#endif

#ifdef GENGINE_SURFACE_LIGHTING
    // Geometry depends on sample ownership and position only. Complete
    // the address walk before keeping material and BRDF inputs live.
    geAddress.valid=locateSurface(interpolateAtSample(fs_in.FragPos,gl_SampleID),
                                  geAddress.ids,geAddress.weights,geAddress.region);
#endif
#ifdef GENGINE_VIEW_LIGHTS
    geSunPlane=unitOr(cross(dFdx(fs_in.FragPos),dFdy(fs_in.FragPos)),unitOr(fs_in.Normal,vec3(0,1,0)));
#endif
    vec2 surfaceUV=GE_SURFACE_INPUT(fs_in.TexCoords);
    vec2 uvs=surfaceUV*u_tiling;
    vec4 baseTexel = geBaseSample();
    vec3 albedo = baseTexel.rgb;
#ifdef GENGINE_TYPED_MATERIAL
    albedo *= baseColor.rgb;
    float metallic = metallicFactor;
    float roughness = roughnessScale;
    vec4 normalTexel;
#ifdef GENGINE_SHARED_OPAQUE_MATERIAL
    bool paired = (frameTextureMask & 256u) != 0u;
    if (paired) {
        // Opaque UV materials only. Both samples have the same sampler
        // and gradients as the scalar maps. sRGB leaves alpha linear.
        normalTexel = meTexel(normalMap,uvs);
        metallic *= baseTexel.a;
        roughness *= normalTexel.a;
    } else
#else
    const bool paired = false;
#endif
    if ((frameTextureMask & 128u) != 0u) {
        vec4 packedMR=meSurfaceTexel(metallicMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal);
        metallic*=packedMR[SCALAR_CHANNEL(0u)];
        roughness*=packedMR[SCALAR_CHANNEL(2u)];
    } else {
    if ((frameTextureMask & 4u) != 0u)
        metallic *= meSurfaceTexel(metallicMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(0u)];
    if ((frameTextureMask & 8u) != 0u)
        roughness *= meSurfaceTexel(roughnessMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(2u)];
    }
    float ao = (frameTextureMask & 16u) != 0u ? mix(1.0,
        meSurfaceTexel(aoMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(4u)], aoStrength) : 1.0;
    vec3 N = unitOr(GE_SURFACE_INPUT(fs_in.Normal), vec3(0, 1, 0));
    if ((frameTextureMask & 2u) != 0u && normalStrength > 0.0) {
        if (frameMapping == 1)
            N = unitOr(fs_in.NormalMatrix * geTriplanarNormal(normalMap, fs_in.LocalPosition,
                fs_in.LocalNormal, normalStrength, normalConvention == 0 ? -1.0 : 1.0), N);
        else {
            if(!paired)normalTexel=meTexel(normalMap,uvs);
            N = getNormalFromMap(uvs,normalTexel.xyz);
        }
    }
#else
    float metallic  = texture(metallicMap, uvs).r;
    float roughness = texture(roughnessMap, uvs).r * roughnessScale;
    float ao        = texture(aoMap, uvs).r;
    vec3 N = getNormalFromMap(uvs,meTexel(normalMap,uvs).xyz);
#endif
#ifdef GENGINE_VIEW_LIGHTS
    // w=1 gives the vector to the eye. w=0 gives the parallel camera back axis.
    vec4 eye = geSplits[6];
    vec3 V = unitOr(eye.xyz - GE_SURFACE_INPUT(fs_in.FragPos) * eye.w, N);
#else
    vec3 V = unitOr(viewPos - fs_in.FragPos, N);
#endif
#ifdef GENGINE_MESH_LIGHTS
    if(!gl_FrontFacing)N=-N;
    roughness=meFilterRoughness(roughness,unitOr(fs_in.Normal,geSunPlane));
    N=meValidNormal(N,V,geSunPlane);
#endif
    DirectSurface surface = directSurface(N, V, albedo, metallic, roughness);
#ifndef GE_SINGLE_SUN
    preparePrimaryShadows(surface.N);
#endif
    vec3 color = 0.05 * albedo * ao;
#ifdef GENGINE_VIEW_LIGHTS
#ifdef GENGINE_MESH_LIGHTS
    // The authenticated field includes direct emission and indirect transport.
    // Neither the legacy ambient nor a second environment belongs to that sum.
    // Retain helper lanes for all material and normal derivatives. The
    // transport result itself feeds no derivative or texture coordinate.
#ifdef GENGINE_MESH_REFLECTIONS
    vec4 tileP;
    if(meTile>0){
        uint tri=geLightmapFirst+uint(gl_PrimitiveID);
        uint block=3u*(tri>>4u);
        uint bit=1u<<(2u*(tri&15u)+uint(!gl_FrontFacing));
        uint mask=geLightmapWords[block];
        uint side=geLightmapWords[block+2u]+uint(bitCount(mask&(bit-1u)))-3u*((meGeometry[3]+15u)/16u);
        // Authenticated side addresses have at most 30 bits. This
        // exponent bias maps them to finite, normal floats exactly.
        float id=(mask&bit)==0u ? -1. : uintBitsToFloat(side+0x3f800000u);
        tileP=vec4(interpolateAtSample(fs_in.FragPos,gl_SampleID),id);
        color=vec3(0.);
    }else
#endif
    color=gl_HelperInvocation ? vec3(0.) :
        meEvaluate(surface,interpolateAtSample(fs_in.FragPos,gl_SampleID),roughness);
#else
    // Unused yzw lanes of the last two cascade slots carry view-owned sampling inputs.
    // A zero mip count retains the legacy ambient for unassigned or disabled environments.
    if (gl_MaxTextureImageUnits >= 19 && geSplits[14].w > 0.0)
        color = indirectPBR(surface.N, surface.V, surface.F0, albedo, metallic, roughness, ao,
                            geSplits[15].yz, geSplits[15].w, geSplits[14].w - 1.0);
#ifdef GENGINE_DIRECTIONAL_LIGHTMAP
    else {
        vec3 mapped;
        float fallbackWeight;
        bool hasLightmap=lightmapIrradiance(surface.N,mapped,fallbackWeight);
#ifdef GENGINE_IRRADIANCE_FIELD
        if(!hasLightmap || fallbackWeight>0.0)
            color=fieldIrradiance(surface.N)*(1.0-surface.F0)*(1.0-metallic)*albedo*ao;
#endif
        if(hasLightmap){
            vec3 baked=mapped*(1.0-surface.F0)*(1.0-metallic)*albedo*ao;
            color=mix(baked,color,compatibleFade(baked,color,fallbackWeight));
        }
    }
#elif defined(GENGINE_IRRADIANCE_FIELD)
    else
        color=fieldIrradiance(surface.N)*(1.0-surface.F0)*(1.0-metallic)*albedo*ao;
#endif
#endif
#ifdef GE_SINGLE_SUN
    // The frame admitted one unrestricted directional light and no
    // local records. Keep the same BRDF, cascade blend and owner filter.
    if((!frameLights || frameDirectional) && dot(surface.N,lightDir)>0.){
        float visible=1.;
        if(geSplits[1].z!=0. && geReceiveShadows && geShadowOwners.x==0u)
            visible=geDirectionalVisibility(geSunPages[0],0u);
        color+=directBRDF(surface,lightDir)*directionallightColor*visible;
    }
#else
    if (any(notEqual(geShadowOwners, uvec4(0xffffffffu))) || geSplits[0].w>0.) gePrepareSurfaceShadows(surface.N);
#ifdef PROFILE_SHADOW_RECEIVER
    color += geSplits[0].z != 0.0 ? viewDirect(surface) : uniformDirect(surface);
#else
    color += viewDirect(surface);
#endif
#endif
#else
    color += uniformDirect(surface);
#endif

    #ifdef GENGINE_TYPED_MATERIAL
    #ifdef GENGINE_EXTENDED_PBR
    color += ((frameTextureMask & 32u) != 0u)
        ? emissive * meSurfaceTexel(emissiveMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal).rgb
        : emissive;
    #else
    color += emissive;
    #endif
    #endif
#if defined(GENGINE_VIEW_LIGHTS) && !defined(GENGINE_DIRECTIONAL_LIGHTMAP)
    // A stale emissive field has no usable night lighting. The Editor can
    // explicitly request a material preview with coverage and picking intact.
    if(geSplits[14].y!=0.)color=albedo;
#endif
    // Keep all accepted lighting contributions in FP32 until the attachment write.
    // Explicit legacy RGBA8 receivers retain their historical display response.
    color = geLinearHdr ? clamp(color, vec3(0.0), vec3(65504.0)) : pow(color, vec3(1.0/1.8));
    
#ifdef GENGINE_IRRADIANCE_FIELD
    if(geShowUnsupported && !geFieldSupported)color=vec3(1.0,0.0,1.0);
#endif
#ifdef GENGINE_MESH_REFLECTIONS
    if(meTile>0 && !gl_HelperInvocation){
        // Texture filtering and normal derivatives above use the original
        // quad. Only the winning sample can publish its material inputs.
        ivec2 at=ivec2(gl_FragCoord.xy);
        ivec2 local=at-ivec2(meTile-1,0);
        uint tri=geLightmapFirst+uint(gl_PrimitiveID);
        if(local.x>=0 && local.x<imageSize(meSamples).x &&
           imageLoad(meWinners,at,gl_SampleID).x==tri+1u){
            imageStore(meSamples,ivec3(local,0),gl_SampleID,tileP);
            imageStore(meSamples,ivec3(local,1),gl_SampleID,vec4(surface.N,surface.alphaSquared));
            imageStore(meSamples,ivec3(local,2),gl_SampleID,vec4(surface.V,roughness));
            imageStore(meSamples,ivec3(local,3),gl_SampleID,vec4(surface.F0,geSunPlane.x));
            imageStore(meSamples,ivec3(local,4),gl_SampleID,vec4(surface.diffuse,geSunPlane.y));
            imageStore(meSamples,ivec3(local,5),gl_SampleID,vec4(color,geSunPlane.z));
        }
    }
#endif
    FragColor = vec4(color, 1.0);
#endif
}

#ifndef GENGINE_MESH_COMPUTE
float ShadowCalculation(vec3 fragPosWorldSpace)
{

     // get vector between fragment position and light position
    vec3 fragToLight = fragPosWorldSpace - lightPos;
    // use the fragment to light vector to sample from the depth map    
    // float closestDepth = texture(depthMap, fragToLight).r;
    // it is currently in linear range between [0,1], let's re-transform it back to original depth value
    // closestDepth *= far_plane;
    // now get current linear depth as the length between the fragment and light position
    float currentDepth = length(fragToLight);
   
    float shadow = 0.0;
#ifdef GENGINE_VIEW_LIGHTS
    int samples=int(geSplits[2].w+geSplits[3].w);
#else
    const int samples=20;
#endif
    float bias, diskRadius;
#ifdef GENGINE_POINT_TEXEL_SCALE
    if (GENGINE_POINT_TEXEL_SCALE > 0.0) {
        // The 90-degree face spans twice the dominant ray coordinate. The
        // radial depth correction covers the diagonal tap and its nearest texel.
        vec3 ray = abs(fragToLight);
        float faceDepth = max(max(ray.x, ray.y), ray.z);
        float worldTexel = faceDepth * GENGINE_POINT_TEXEL_SCALE;
        float incidence = clamp(dot(normalize(fs_in.Normal), -fragToLight / max(currentDepth, 1e-6)), 0.0, 1.0);
        float slope = sqrt(max(1.0 - incidence * incidence, 0.0)) / max(incidence, 0.05);
        bias = worldTexel * (1.2 + 4.5 * slope);
        diskRadius = 1.5 * worldTexel;
    } else
#endif
    {
        bias = 0.15;
        float viewDistance = length(viewPos - fragPosWorldSpace);
        diskRadius = (1.0 + (viewDistance / pointShadowfarPlane)) / 25.0;
    }
    for(int i = 0; i < samples; ++i)
    {
        //float closestDepth = 0.01f;
        float closestDepth = texture(pointShadowDepthMap, fragToLight + gridSamplingDisk[i] * diskRadius).r;
        closestDepth *= pointShadowfarPlane;   // undo mapping [0;1]
        if(currentDepth - bias > closestDepth)
        {
            shadow += 1.0;
        }
    }
    shadow /= float(samples);
        
    return shadow;
}
#endif
