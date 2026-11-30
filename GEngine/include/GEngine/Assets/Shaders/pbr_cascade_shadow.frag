#version 450 core
//out vec4 FragColor;

layout(location = 0) out vec4 FragColor;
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

// Phase 42 frame consumer. False by default preserves legacy callers. The
// existing BRDF/shadow equations are unchanged for contributing frame lights.
uniform bool frameLights;
uniform bool frameDirectional;
uniform bool framePoint;
uniform bool frameDirectionalShadows;
uniform bool framePointShadows;
// Default-off for legacy callers; the frame adapter supplies validated typed data.
uniform bool frameSpot;
uniform bool frameSpotShadows;
uniform sampler2D spotShadowMap;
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
    vec2 texel=1.0/vec2(textureSize(spotShadowMap,0));
    float visible=0.0;
    int radius=clamp(spotPcfRadius,0,2);
    for(int y=-radius;y<=radius;++y)for(int x=-radius;x<=radius;++x) {
        vec2 uv=p.xy+vec2(x,y)*texel;
        // Samples outside the cone are unoccluded; never repeat a depth edge.
        visible+=(any(lessThan(uv,vec2(0))) || any(greaterThan(uv,vec2(1))) ||
                  p.z-spotShadowBias<=texture(spotShadowMap,uv).r)?1.0:0.0;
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

vec3 getNormalFromMap(vec2 uvs)
{
    vec3 tangentNormal = texture(normalMap, uvs).xyz * 2.0 - 1.0;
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
    vec3 N = normalize(fs_in.Normal);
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
    vec3 T = normalize(Q1*st2.t - Q2*st1.t);
    vec3 B = -normalize(cross(N, T));
#endif
    mat3 TBN = mat3(T, B, N);

    return normalize(TBN * tangentNormal);
}

float DistributionGGX(vec3 N, vec3 H, float roughness)
{
    float a = roughness*roughness;
    float a2 = a*a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH*NdotH;

    float nom   = a2;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
    denom = PI * denom * denom;

#ifdef GENGINE_TYPED_MATERIAL
    // Authored roughness includes zero; bound the singular floating-point limit.
    return nom / max(denom, 0.0000001);
#else
    return nom / denom;
#endif
}

float GeometrySchlickGGX(float NdotV, float roughness)
{
    float r = (roughness + 1.0);
    float k = (r*r) / 8.0;

    float nom   = NdotV;
    float denom = NdotV * (1.0 - k) + k;

    return nom / denom;
}

float GeometrySmith(vec3 N, vec3 V, vec3 L, float roughness)
{
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    float ggx2 = GeometrySchlickGGX(NdotV, roughness);
    float ggx1 = GeometrySchlickGGX(NdotL, roughness);

    return ggx1 * ggx2;
}
// ----------------------------------------------------------------------------
vec3 fresnelSchlick(float cosTheta, vec3 F0)
{
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// array of offset direction for sampling
vec3 gridSamplingDisk[20] = vec3[]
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
    for(int x = -1; x <= 1; ++x)
    {
        for(int y = -1; y <= 1; ++y)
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

vec3 SpotContribution(vec3 N, vec3 V, vec3 albedo, float metallic, float roughness, vec3 F0)
{
    vec3 delta = spotPosition - fs_in.FragPos;
    float distanceToSpot = length(delta);
    // A coincident source has no ray direction; range is an authored finite cutoff.
    if (distanceToSpot <= 0.0001 || distanceToSpot >= spotRange) return vec3(0.0);
    vec3 Ls = delta / distanceToSpot;
    float cosine = dot(-Ls, spotDirection);
    float cone = spotInnerCos == spotOuterCos ? step(spotOuterCos, cosine)
        : clamp((cosine - spotOuterCos) / (spotInnerCos - spotOuterCos), 0.0, 1.0);
    if (cone <= 0.0 || dot(N, Ls) <= 0.0) return vec3(0.0);
    vec3 halfVector = V + Ls;
    if (dot(halfVector, halfVector) <= 0.00000001) return vec3(0.0);
    vec3 Hs = normalize(halfVector);
    vec3 F = fresnelSchlick(max(dot(Hs, V), 0.0), F0);
    vec3 specular = DistributionGGX(N, Hs, roughness) * GeometrySmith(N, V, Ls, roughness) * F
        / (4.0 * max(dot(N, V), 0.0) * max(dot(N, Ls), 0.0) + 0.0001);
    float inverseRange = GENGINE_PUNCTUAL_INV_RANGES.y;
    float relativeDistance = inverseRange > 0.0 ? distanceToSpot * inverseRange : distanceToSpot / spotRange;
    float rangeWeight = 1.0 - relativeDistance;
    float attenuation = (80.0 / distanceToSpot) * rangeWeight * rangeWeight;
    if (inverseRange > 0.0) {
        attenuation *= finiteRangeWindow(relativeDistance, GENGINE_SPOT_FALLOFF);
        if (GENGINE_ANGULAR_FALLOFF == 0.0) cone = smoothstep(0.0, 1.0, cone);
        else if (GENGINE_ANGULAR_FALLOFF == 2.0) cone *= cone;
    }
    vec3 radiance = spotColor * (attenuation * cone);
    return ((vec3(1.0) - F) * (1.0 - metallic) * albedo / PI + specular) * radiance * max(dot(N, Ls), 0.0)
        * SpotVisibility(fs_in.FragPos);
}

void main()
{      

    vec2 uvs = vec2(fs_in.TexCoords.x * u_tiling.x, fs_in.TexCoords.y * u_tiling.y);
    vec3 albedo     = geBaseSample().rgb;
#ifdef GENGINE_TYPED_MATERIAL
    albedo *= baseColor.rgb;
    float metallic = metallicFactor;
    if ((frameTextureMask & 4u) != 0u)
        metallic *= geSampleSurface(metallicMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(0u)];
    float roughness = roughnessScale;
    if ((frameTextureMask & 8u) != 0u)
        roughness *= geSampleSurface(roughnessMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(2u)];
    // The exact-zero glossy endpoint uses a finite numerical GGX width.
    roughness = max(roughness, 0.001);
    float ao = (frameTextureMask & 16u) != 0u ? mix(1.0,
        geSampleSurface(aoMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal)[SCALAR_CHANNEL(4u)], aoStrength) : 1.0;
    vec3 N = normalize(fs_in.Normal);
    if ((frameTextureMask & 2u) != 0u && normalStrength > 0.0) {
        if (frameMapping == 1)
            N = normalize(fs_in.NormalMatrix * geTriplanarNormal(normalMap, fs_in.LocalPosition,
                fs_in.LocalNormal, normalStrength, normalConvention == 0 ? -1.0 : 1.0));
        else N = getNormalFromMap(uvs);
    }
#else
    float metallic  = texture(metallicMap, uvs).r;
    float roughness = texture(roughnessMap, uvs).r * roughnessScale;
    float ao        = texture(aoMap, uvs).r;
//    float metallic  = texture(metallicMap, fs_in.TexCoords).r;
//    float roughness = texture(roughnessMap, fs_in.TexCoords).r;
//    float ao        = texture(aoMap, fs_in.TexCoords).r;

    vec3 N = getNormalFromMap(uvs);
#endif
    //vec3 N = normalize(fs_in.Normal);
    vec3 V = normalize(viewPos - fs_in.FragPos);

    // calculate reflectance at normal incidence; if dia-electric (like plastic) use F0 
    // of 0.04 and if it's a metal, use the albedo color as F0 (metallic workflow)    
    //vec3 F0 = metalness; 
    //vec3 F0 = vec3(1); 
    vec3 F0 = mix(metalness, albedo, metallic);


    // reflectance equation
    vec3 point_light_Lo = vec3(0.0);
    vec3 directional_light_Lo = vec3(0.0);

    // calculate per-light radiance
    vec3 toPoint = lightPos - fs_in.FragPos;
    float distanceToPoint = length(toPoint);
    float inverseDistance = distanceToPoint > 0.0 ? 1.0 / distanceToPoint : 0.0;
    vec3 L = toPoint * inverseDistance;
    vec3 H = normalize(V + L);
    float rangeWeight = GENGINE_PUNCTUAL_INV_RANGES.x > 0.0 && distanceToPoint >= pointShadowfarPlane ? 0.0
        : finiteRangeWindow(distanceToPoint * GENGINE_PUNCTUAL_INV_RANGES.x, GENGINE_POINT_FALLOFF);
    float attenuation = (80.0 * inverseDistance) * rangeWeight;
    vec3 radiance = pointlightColor * attenuation;

    // calculate directional light radiance
    vec3 H_ = normalize(V + lightDir);
    vec3 radiance_ = directionallightColor;




    // Cook-Torrance BRDF
    float NDF = DistributionGGX(N, H, roughness);   
    float NDF_ = DistributionGGX(N, H_, roughness);   
    float G   = GeometrySmith(N, V, L, roughness);  
    float G_  = GeometrySmith(N, V, lightDir, roughness);
    vec3 F    = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 F_   = fresnelSchlick(max(dot(H_,V), 0.0), F0);
           
    vec3 numerator    = NDF * G * F; 
    vec3 numerator_   = NDF_ * G_ * F_;
    float denominator = 4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0) + 0.0001; // + 0.0001 to prevent divide by zero
    float denominator_ = 4.0 * max(dot(N, V), 0.0) * max(dot(N, lightDir), 0.0) + 0.0001; // + 0.0001 to prevent divide by zero
    vec3 specular = numerator / denominator;
    vec3 specular_ = numerator_ / denominator_;
        
    // kS is equal to Fresnel
    vec3 kS = F;
    vec3 kS_ = F_;
    // for energy conservation, the diffuse and specular light can't
    // be above 1.0 (unless the surface emits light); to preserve this
    // relationship the diffuse component (kD) should equal 1.0 - kS.
    vec3 kD = vec3(1.0) - kS;
    vec3 kD_ = vec3(1.0) - kS_;
    // multiply kD by the inverse metalness such that only non-metals 
    // have diffuse lighting, or a linear blend if partly metal (pure metals
    // have no diffuse light).
    kD *= 1.0 - metallic;	
    kD_ *= 1.0 - metallic;

    // scale light by NdotL
    float NdotL = max(dot(N, L), 0.0);     
    float NdotL_ = max(dot(N, lightDir), 0.0);

    // add to outgoing radiance Lo
    point_light_Lo += (kD * albedo / PI + specular) * radiance * NdotL;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again
    directional_light_Lo += (kD_ * albedo / PI + specular_) * radiance_ * NdotL_;  // note that we already multiplied the BRDF by the Fresnel (kS) so we won't multiply by kS again


    // ambient lighting (note that the next IBL tutorial will replace 
    // this ambient lighting with environment lighting).
    vec3 ambient = vec3(0.05) * albedo * ao;

     // calculate shadow
    float cascade_shadow = (!frameLights || (frameDirectional && frameDirectionalShadows)) ? CascadeShadowCalculation(fs_in.FragPos) : 0.0;
    
    vec3 color = ambient;
    if ((!frameLights || framePoint) && rangeWeight > 0.0) {
        float pointShadow = (!frameLights || framePointShadows) ? ShadowCalculation(fs_in.FragPos) : 0.0;
        color += (1.0 - pointShadow) * point_light_Lo;
    }
    if (!frameLights || frameDirectional) color += (1 - cascade_shadow) * directional_light_Lo;
    if (frameLights && frameSpot) color += SpotContribution(N, V, albedo, metallic, roughness, F0);
    //vec3 color = ambient + point_light_Lo ;//+ directional_light_Lo;
    // HDR tonemapping
    //color = color / (color + vec3(1.0));

    #ifdef GENGINE_TYPED_MATERIAL
    #ifdef GENGINE_EXTENDED_PBR
    color += ((frameTextureMask & 32u) != 0u)
        ? emissive * geSampleSurface(emissiveMap, fs_in.TexCoords, fs_in.LocalPosition, fs_in.LocalNormal).rgb
        : emissive;
    #else
    color += emissive;
    #endif
    #endif
    // gamma correct
    color = pow(color, vec3(1.0/1.8));
    
    FragColor = vec4(color, 1.0);


   /* vec2 uvs = vec2(fs_in.TexCoords.x * u_tiling.x, fs_in.TexCoords.y * u_tiling.y);
    vec3 color = texture(diffuseTexture, uvs).rgb;
    vec3 normal = normalize(fs_in.Normal);
    vec3 ambientlightColor = vec3(0.2);
    // ambient
    vec3 ambient = 0.2 * color;

    // directional diffuse
    float directional_diff = max(dot(lightDir, normal), 0.0);
    vec3 directional_diffuse = directional_diff * ambientlightColor;

    // directional specular
    vec3 viewDir = normalize(viewPos - fs_in.FragPos);
    vec3 reflectDir = reflect(-lightDir, normal);
    float spec = 0.0;
    vec3 halfwayDir = normalize(lightDir + viewDir);  
    spec = pow(max(dot(normal, halfwayDir), 0.0), 64.0);
    vec3 directional_specular = spec * ambientlightColor;    

    // point light diffuse
    float distance_ = length(lightPos - fs_in.FragPos);
    //float attenuation = 1.0;
    float attenuation = 20.0 / distance_;
    vec3 point_light_dir = normalize(lightPos - fs_in.FragPos);
    float point_light_diff = max(dot(point_light_dir, normal), 0.0);
    vec3 point_light_diffuse = (point_light_diff * pointlightColor) * attenuation;

    // point light specular
    vec3 point_light_reflect_dir = reflect(-point_light_dir, normal);
    float point_light_spec = 0.0;
    vec3 point_light_halfway_dir = normalize(point_light_dir + viewDir);
    point_light_spec = pow(max(dot(normal, point_light_halfway_dir), 0.0), 64.0);
    vec3 point_light_specular = (point_light_spec * pointlightColor) * attenuation;


    // calculate shadow
    float point_light_shadow = ShadowCalculation(fs_in.FragPos);
    float cascade_shadow = CascadeShadowCalculation(fs_in.FragPos); 
   
    //vec3 lighting = ambient + (diffuse + specular) * color;
    //vec3 lighting = (ambient + (1.0 - cascade_shadow) * (directional_diffuse + directional_specular)) * color; 
    vec3 lighting = ambient * color + (1.0 - cascade_shadow) * (directional_diffuse + directional_specular) * color + (1 - point_light_shadow) * (point_light_diffuse + point_light_specular) * color;  


    //vec3 lighting = ambient + (1 - point_light_shadow) * (point_light_diffuse + point_light_specular);  
    //vec3 lighting = ambient * color + (point_light_diffuse + point_light_specular) * color;
     // HDR tonemapping
    //lighting = lighting / (lighting + vec3(1.0));
    lighting = pow(lighting, vec3(1.0/1.7)); // Convert to linear space
    FragColor = vec4(lighting, 1.0);
*/
  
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
    int samples = 20;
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

