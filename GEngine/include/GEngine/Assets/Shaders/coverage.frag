#version 450 core
#if defined(PICKING) || defined(SPOT) || defined(VERTEX_LAYERS)
in vec2 vertexUV;
in vec3 vertexLocalPosition, vertexLocalNormal;
flat in int gePickingPixel;
#define fragmentUV vertexUV
#define fragmentLocalPosition vertexLocalPosition
#define fragmentLocalNormal vertexLocalNormal
#else
in vec2 fragmentUV;
in vec3 fragmentLocalPosition, fragmentLocalNormal;
#endif
#ifdef SELECTION
#ifdef MULTIPLE_CLASSES
layout(location=0) out vec2 selectedCoverage;
uniform bool hoverCoverage;
#else
layout(location=0) out float selectedCoverage;
#endif
#elif defined(PICKING)
layout(location=0) out int pixel;
#endif
#ifdef POINT
in vec4 FragPos;
uniform vec3 lightPos;
uniform float far_plane;
uniform bool geOwnedDepth;
uniform vec4 geDepthOriginRange;
#endif
uniform bool frameMasked;
uniform sampler2D frameCoverage;
uniform vec2 frameTiling;
uniform float frameAlphaCutoff, frameOpacity;
void main() {
#if defined(SELECTION) || defined(OWNER_IDS)
    if(frameMasked || frameAlphaMode==2) {
#else
    if(frameMasked) {
#endif
        float alpha = (!frameTyped || frameHasBaseColor) ? geSampleSurface(frameCoverage,
            fragmentUV, fragmentLocalPosition, fragmentLocalNormal).a : 1.0;
#if defined(SELECTION) || defined(OWNER_IDS)
        if(frameMasked ? alpha*frameOpacity*frameBaseAlpha < frameAlphaCutoff : alpha*frameOpacity*frameBaseAlpha <= 0.0) discard;
#else
        if(alpha*frameOpacity*frameBaseAlpha < frameAlphaCutoff) discard;
#endif
    }
#if defined(SELECTION) || defined(OWNER_IDS)
    if(frameOpacity*frameBaseAlpha<=0.0) discard;
#endif
#ifdef SELECTION
#ifdef MULTISAMPLE
    // Static use requests per-sample gl_FragCoord and coverage evaluation.
    if(gl_SampleID<0) discard;
#endif
#ifdef MULTIPLE_CLASSES
    selectedCoverage=hoverCoverage?vec2(-1.0,1.0-gl_FragCoord.z):vec2(1.0-gl_FragCoord.z,-1.0);
#else
    selectedCoverage=1.0-gl_FragCoord.z;
#endif
#elif defined(PICKING)
    pixel=gePickingPixel;
#endif
#ifdef POINT
    gl_FragDepth=geOwnedDepth?length(FragPos.xyz-geDepthOriginRange.xyz)/geDepthOriginRange.w:length(FragPos.xyz-lightPos)/far_plane;
#endif
}
