#version 450 core
flat in uvec2 address;
layout(location=1) out uint winner;
#ifdef MASKED
layout(std430,binding=0) readonly buffer Materials { uvec4 words[]; };
in vec2 uv;
uniform sampler2D albedoMap;
#else
layout(early_fragment_tests) in;
#endif

void main() {
#ifdef SIDE_OWNERS
    // Preserve each receiver's sampling frequency. Ordinary forward UV
    // masks use one center sample. The baked side field uses four UVs.
    uint m=address.y;
    uint first=address.x>>1u;
    vec2 tiling=uintBitsToFloat(words[m+1u].xy);
    vec4 alpha=vec4(1.);
    if((words[m+1u].w&1u)!=0u){
        if(first>=0x40000000u)alpha=vec4(texture(albedoMap,uv*tiling).a);
        else for(int s=0;s<4;++s)
            alpha[s]=texture(albedoMap,interpolateAtSample(uv,s)*tiling).a;
    }
    bvec4 holes=lessThan(alpha*uintBitsToFloat(words[m].z)*uintBitsToFloat(words[m+2u].w),
                         vec4(uintBitsToFloat(words[m].y)));
    gl_SampleMask[0]=(holes.x?0:1)|(holes.y?0:2)|(holes.z?0:4)|(holes.w?0:8);
    winner=first+uint(gl_PrimitiveID);
#else
#ifdef MASKED
    // Keep the reference sample interpolation, helper gradients, tiling and alpha test.
    uint m=address.y;
    vec2 st=interpolateAtSample(uv,gl_SampleID)*uintBitsToFloat(words[m+1u].xy);
    float width=inversesqrt(float(max(1,gl_NumSamples)));
    float opacity=(words[m+1u].w&1u)!=0u ?
        textureGrad(albedoMap,st,dFdx(st)*width,dFdy(st)*width).a : 1.;
    if(opacity*uintBitsToFloat(words[m].z)*uintBitsToFloat(words[m+2u].w)
        <uintBitsToFloat(words[m].y)) discard;
#endif
    // Each mapped instance has a disjoint range. Zero means background.
    uint triangle=(address.x>>1u)+uint(gl_PrimitiveID);
    winner=(triangle+1u)|(gl_FrontFacing?0u:0x80000000u);
#endif
}
