#version 450 core
#ifdef MULTISAMPLE
#define SAMPLE s
#define DEPTH_SAMPLER sampler2DMS
#define STENCIL_SAMPLER usampler2DMS
#else
#define SAMPLE 0
#define DEPTH_SAMPLER sampler2D
#define STENCIL_SAMPLER usampler2D
#endif
#ifdef SHARED_VISIBILITY
uniform STENCIL_SAMPLER selectedStencil;
#ifdef MULTIPLE_CLASSES
uniform bool resolveOwners;
#endif
#else
uniform DEPTH_SAMPLER selectedSamples;
#endif
uniform DEPTH_SAMPLER selectedDepth;
uniform int sampleCount;
layout(location=0) out vec4 selectedCoverage;
void main() {
    ivec2 p=ivec2(gl_FragCoord.xy);
    vec2 count=vec2(0),nearest=vec2(0);
#if defined(SHARED_VISIBILITY) && defined(MULTIPLE_CLASSES)
    uint visibleOwner=0u;
#endif
    for(int s=0;s<sampleCount;++s) {
#ifdef SHARED_VISIBILITY
        uint stencil=texelFetch(selectedStencil,p,SAMPLE).r;
#ifdef MULTIPLE_CLASSES
        uint kind=stencil&3u;
#else
        uint kind=stencil&1u;
#endif
        float reversedDepth=1.0-texelFetch(selectedDepth,p,SAMPLE).r;
#ifdef MULTIPLE_CLASSES
        if(resolveOwners && (kind&1u)!=0u && (count.x==0.0 || reversedDepth>nearest.x)) visibleOwner=stencil>>4u;
#endif
        if((kind&1u)!=0u) {count.x+=1.0;nearest.x=max(nearest.x,reversedDepth);}
        if((kind&2u)!=0u) {count.y+=1.0;nearest.y=max(nearest.y,reversedDepth);}
#else
#ifdef MULTIPLE_CLASSES
        vec2 c=texelFetch(selectedSamples,p,SAMPLE).rg;
#else
        vec2 c=vec2(texelFetch(selectedSamples,p,SAMPLE).r,-1.0);
#endif
        float scene=1.0-texelFetch(selectedDepth,p,SAMPLE).r;
        // Nearest projected surface in each class, allowing one depth24 step.
        if(c.r>=0.0 && c.r+5.960465e-8>=scene) {count.x+=1.0;nearest.x=max(nearest.x,c.r);}
        if(c.g>=0.0 && c.g+5.960465e-8>=scene) {count.y+=1.0;nearest.y=max(nearest.y,c.g);}
#endif
    }
    vec4 resolved=vec4(count.x/float(sampleCount),1.0-nearest.x,count.y/float(sampleCount),1.0-nearest.y);
#if defined(SHARED_VISIBILITY) && defined(MULTIPLE_CLASSES)
    if(resolveOwners)resolved.a=float(visibleOwner);
#endif
    selectedCoverage=resolved;
}
