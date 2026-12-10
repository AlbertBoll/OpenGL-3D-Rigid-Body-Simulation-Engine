#version 450 core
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

const float PI = 3.14159265359;

vec3 unitOr(vec3 v, vec3 fallback)
{
    float squared = dot(v, v);
    return squared > 1e-24 ? v * inversesqrt(squared) : fallback;
}

vec3 getNormalFromMap(vec2 uvs)
{
    vec3 tangentNormal = texture(normalMap, uvs).xyz * 2.0 - 1.0;
#ifdef GENGINE_SHARED_OPAQUE_MATERIAL
    // Called only for a bound normal map. The original basic declaration used
    // a derivative basis, a negative bitangent and the authored green sign.
    if ((materialChannels & 127u) == 0u && (frameTextureMask & 32u) == 0u && normalConvention == 0) {
        vec3 n = unitOr(fs_in.Normal, vec3(0, 1, 0));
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
    vec3 N = unitOr(fs_in.Normal, vec3(0, 1, 0));
#ifdef GENGINE_EXTENDED_PBR
    float determinant = st1.s*st2.t - st1.t*st2.s;
    vec3 dPdu = (Q1*st2.t - Q2*st1.t) * sign(determinant);
    vec3 dPdv = (Q2*st1.s - Q1*st2.s) * sign(determinant);
    if ((frameTextureMask & 64u) != 0u) {
        dPdu=fs_in.WorldTangent;
        dPdv=fs_in.WorldBitangent;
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
    float alphaSquared, smithK, viewVisibility;
};

DirectSurface directSurface(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness)
{
    float r = clamp(roughness, 0.045, 1.0);
    float alpha = r * r;
    float k = (r + 1.0) * (r + 1.0) * 0.125;
    float nv = max(dot(N, V), 0.0);
    return DirectSurface(N, V, mix(metalness, albedo, metallic), (1.0 - metallic) * albedo / PI,
        alpha * alpha, k, nv > 0.0 ? 0.25 / (nv * (1.0 - k) + k) : 0.0);
}

#ifdef GENGINE_VIEW_LIGHTS
layout(binding = 19) uniform samplerCube geIrradiance;
layout(binding = 20) uniform samplerCube gePrefiltered;
layout(binding = 21) uniform sampler2D geBrdfLut;
#ifdef GENGINE_LOCAL_PROBE
layout(binding = 22) uniform samplerCube geLocalIrradiance;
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

vec3 environmentDirection(vec3 v, vec2 yaw)
{
    return vec3(yaw.x * v.x - yaw.y * v.z, v.y, yaw.y * v.x + yaw.x * v.z);
}

vec3 indirectPBR(vec3 N, vec3 V, vec3 F0, vec3 albedo, float metallic, float roughness,
                 float ao, vec2 yaw, float radiance, float lastMip)
{
    float r = clamp(roughness, 0.0, 1.0);
    vec2 ab = textureLod(geBrdfLut, vec2(clamp(dot(N,V), 0.0, 1.0), r), 0.0).rg;
    vec3 specularWeight = clamp(F0 * ab.x + ab.y, 0.0, 1.0);
    vec3 diffuseWeight = (1.0 - specularWeight) * (1.0 - metallic) * albedo;
    // The irradiance cube stores E/pi. Both cubes share a radiance scale; the LUT is dimensionless.
    vec3 diffuse = textureLod(geIrradiance, environmentDirection(N, yaw), 0.0).rgb;
    vec3 reflected = environmentDirection(reflect(-V,N), yaw);
    vec3 specular = textureLod(gePrefiltered, reflected, r * lastMip).rgb;
#ifdef GENGINE_LOCAL_PROBE
    vec3 edge = min(fs_in.FragPos - geLocalMinimum.xyz, geLocalMaximum.xyz - fs_in.FragPos);
    float weight = smoothstep(0.0, geLocalMinimum.w, min(edge.x, min(edge.y, edge.z)));
    float secondaryWeight = 0.0;
    if (geSecondaryBlend > 0.0)
        secondaryWeight = diffuseSampleWeight(geSecondaryOrigin.xyz, geSecondaryMinimum, geSecondaryMaximum, geSecondaryBlend);
    float roomWeight = 0.0;
    if (geRoomBlend > 0.0)
        roomWeight = diffuseSampleWeight(geRoomOrigin, geRoomMinimum, geRoomMaximum, geRoomBlend);
    if (weight > 0.0 || secondaryWeight > 0.0 || roomWeight > 0.0) {
        vec3 reflectedLight = specular * radiance;
        vec3 ambientLight = diffuse * radiance;
        if (geLocalModes.x != 0 && weight > 0.0) {
            vec3 direction = probeReflectionDirection(fs_in.FragPos, reflect(-V, N));
            vec3 room = textureLod(geLocalPrefiltered, direction, r * geLocalMaximum.w).rgb;
            reflectedLight = mix(reflectedLight, room * geLocalOrigin.w, weight);
        }
        if (geLocalModes.y != 0 && weight > 0.0) {
            vec3 room = textureLod(geLocalIrradiance, N, 0.0).rgb;
            float diffuseCoverage = geSecondaryBlend > 0.0 ? weight * sampleFacing(geLocalOrigin.xyz) : weight;
            ambientLight = mix(ambientLight, room * geLocalOrigin.w, diffuseCoverage);
        }
        if (secondaryWeight > 0.0)
            ambientLight = mix(ambientLight, bakedIrradiance(N, geSecondarySH) * geSecondaryOrigin.w, secondaryWeight);
        if (roomWeight > 0.0)
            ambientLight = mix(ambientLight, bakedIrradiance(N, geRoomSH), roomWeight);
        return (diffuseWeight * ambientLight + specularWeight * reflectedLight) * ao;
    }
#endif
    return (diffuseWeight * diffuse + specularWeight * specular) * (ao * radiance);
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
    float specular = distribution * s.viewVisibility / (nl * (1.0 - s.smithK) + s.smithK);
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

vec4 geBaseSample()
{
#ifdef GENGINE_TYPED_MATERIAL
    return frameHasBaseColor ? geSampleSurface(albedoMap, fs_in.TexCoords,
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

float geCascadeVisibility(sampler2DArray page, uint owner, int layer)
{
    mat4 matrix=geOwnerCascades[int(owner)*5+layer];
    vec3 p=(matrix*vec4(fs_in.FragPos,1)).xyz*.5+.5;
    if(any(lessThan(p,vec3(0))) || any(greaterThan(p,vec3(1))))return 1.0;
    vec4 settings=geOwnerFilters[owner];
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
    float tangent=settings.y;
    if(tangent<=0.)return step(receiver,textureLod(page,at,0.0).r);
    // Orthographic z is affine. Convert the normalized depth difference to
    // metres before projecting a world-space penumbra into this cascade.
    float metresPerDepth=scale.z;
    vec2 uvPerMetre=scale.xy;
    vec2 search=min(vec2(12.*texel),max(p.z,0.)*metresPerDepth*tangent*uvPerMetre);
    float total=0.,count=0.;
    for(int i=0;i<int(geSplits[2].w);++i){
        float d=textureLod(page,vec3(p.xy+geShadowDisk[i]*search,at.z),0.0).r;
        if(d<receiver){total+=d;count+=1.;}
    }
    if(count==0.)return step(receiver,textureLod(page,at,0.0).r);
    vec2 radius=min(vec2(12.*texel),max(0.,p.z-total/count)*metresPerDepth*tangent*uvPerMetre);
    float lit=0.;
    for(int i=0;i<int(geSplits[3].w);++i)lit+=step(receiver,textureLod(page,vec3(p.xy+geShadowDisk[i]*radius,at.z),0.0).r);
    return lit/12.;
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

void main()
{      

    vec2 uvs = vec2(fs_in.TexCoords.x * u_tiling.x, fs_in.TexCoords.y * u_tiling.y);
    vec3 albedo     = geBaseSample().rgb;
#ifdef GENGINE_TYPED_MATERIAL
    albedo *= baseColor.rgb;
    float metallic = metallicFactor;
    float roughness = roughnessScale;
    if ((frameTextureMask & 128u) != 0u) {
        vec4 packedMR=geSampleSurface(metallicMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal);
        metallic*=packedMR[SCALAR_CHANNEL(0u)];
        roughness*=packedMR[SCALAR_CHANNEL(2u)];
    } else {
    if ((frameTextureMask & 4u) != 0u)
        metallic *= geSampleSurface(metallicMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(0u)];
    if ((frameTextureMask & 8u) != 0u)
        roughness *= geSampleSurface(roughnessMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(2u)];
    }
    float ao = (frameTextureMask & 16u) != 0u ? mix(1.0,
        geSampleSurface(aoMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(4u)], aoStrength) : 1.0;
    vec3 N = unitOr(fs_in.Normal, vec3(0, 1, 0));
    if ((frameTextureMask & 2u) != 0u && normalStrength > 0.0) {
        if (frameMapping == 1)
            N = unitOr(fs_in.NormalMatrix * geTriplanarNormal(normalMap, fs_in.LocalPosition,
                fs_in.LocalNormal, normalStrength, normalConvention == 0 ? -1.0 : 1.0), N);
        else N = getNormalFromMap(uvs);
    }
#else
    float metallic  = texture(metallicMap, uvs).r;
    float roughness = texture(roughnessMap, uvs).r * roughnessScale;
    float ao        = texture(aoMap, uvs).r;
    vec3 N = getNormalFromMap(uvs);
#endif
#ifdef GENGINE_VIEW_LIGHTS
    // w=1 gives the vector to the eye. w=0 gives the parallel camera back axis.
    vec4 eye = geSplits[6];
    vec3 V = unitOr(eye.xyz - fs_in.FragPos * eye.w, N);
#else
    vec3 V = unitOr(viewPos - fs_in.FragPos, N);
#endif
    DirectSurface surface = directSurface(N, V, albedo, metallic, roughness);
    preparePrimaryShadows(surface.N);
    vec3 color = 0.05 * albedo * ao;
#ifdef GENGINE_VIEW_LIGHTS
    // Unused yzw lanes of the last two cascade slots carry view-owned sampling inputs.
    // A zero mip count retains the legacy ambient for unassigned or disabled environments.
    if (gl_MaxTextureImageUnits >= 19 && geSplits[14].w > 0.0)
        color = indirectPBR(surface.N, surface.V, surface.F0, albedo, metallic, roughness, ao,
                            geSplits[15].yz, geSplits[15].w, geSplits[14].w - 1.0);
    if (any(notEqual(geShadowOwners, uvec4(0xffffffffu))) || geSplits[0].w>0.) gePrepareSurfaceShadows(surface.N);
#ifdef PROFILE_SHADOW_RECEIVER
    color += geSplits[0].z != 0.0 ? viewDirect(surface) : uniformDirect(surface);
#else
    color += viewDirect(surface);
#endif
#else
    color += uniformDirect(surface);
#endif

    #ifdef GENGINE_TYPED_MATERIAL
    #ifdef GENGINE_EXTENDED_PBR
    color += ((frameTextureMask & 32u) != 0u)
        ? emissive * geSampleSurface(emissiveMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal).rgb
        : emissive;
    #else
    color += emissive;
    #endif
    #endif
    // Keep all accepted lighting contributions in FP32 until the attachment write.
    // Explicit legacy RGBA8 receivers retain their historical display response.
    color = geLinearHdr ? clamp(color, vec3(0.0), vec3(65504.0)) : pow(color, vec3(1.0/1.8));
    
    FragColor = vec4(color, 1.0);
}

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

