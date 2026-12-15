#version 450 core

#ifdef MULTISAMPLE
#define SAMPLE_INDEX gl_SampleID
#define DEPTH_SAMPLER sampler2DMS
#define STENCIL_SAMPLER usampler2DMS
#else
#define SAMPLE_INDEX 0
#define DEPTH_SAMPLER sampler2D
#define STENCIL_SAMPLER usampler2D
#endif
uniform sampler2D selectedMask;
uniform usampler2D occupiedTiles;
uniform bool useOccupiedTiles;
uniform DEPTH_SAMPLER sceneDepth;
#if !defined(SHARED_VISIBILITY)
uniform DEPTH_SAMPLER selectedSamples;
#elif defined(MULTIPLE_CLASSES)
uniform STENCIL_SAMPLER selectedStencil;
#endif
uniform ivec2 regionOrigin,regionSize;
uniform vec2 pixelsPerDip;
layout(location=0) out vec4 color;
vec4 coverage(ivec2 p) {
  if(any(lessThan(p,ivec2(0))) || any(greaterThanEqual(p,regionSize))) return vec4(0);
  return texelFetch(selectedMask,p,0);
}
#ifdef MULTIPLE_CLASSES
uniform int selectionLayers; // 0 primary or hover, 1 shared silhouette, 2 authored boundaries
layout(binding=4) uniform sampler2D ownerEdges;
float layerDepth(ivec2 p) {
#ifdef SHARED_VISIBILITY
  return texelFetch(sceneDepth,p,SAMPLE_INDEX).r;
#else
  return 1.0-texelFetch(selectedSamples,p,SAMPLE_INDEX).r;
#endif
}
bool nearerSelectedLayer(ivec2 p,ivec2 delta,float scene) {
  // A separate selected surface can contour in front of the occluder. Use the
  // same sample position and the affine screen-space depth of a triangle.
  // Reserve the measured curvature and depth quantization at a discontinuity.
  ivec2 q=p+delta,r=q+delta,t=r+delta;
  if(coverage(q).r<1.0 || coverage(r).r<1.0 || coverage(t).r<1.0)return false;
  float a=layerDepth(q),b=layerDepth(r),c=layerDepth(t);
  return max(a,a+(a-b))+2.0*abs((a-b)-(b-c))+3.576279e-7<scene;
}
#endif
void main() {
  ivec2 p=ivec2(gl_FragCoord.xy)-regionOrigin;
  vec4 centerCoverage=coverage(p);
  float center=centerCoverage.r;
#ifdef MULTIPLE_CLASSES
  if(selectionLayers==2){
#ifdef SHARED_VISIBILITY
    bool selectedHere=(texelFetch(selectedStencil,p,SAMPLE_INDEX).r&1u)!=0u;
#else
    float surface=texelFetch(selectedSamples,p,SAMPLE_INDEX).r;
    bool selectedHere=surface>=0.0 && surface+5.960465e-8>=1.0-texelFetch(sceneDepth,p,SAMPLE_INDEX).r;
#endif
    if(selectedHere){
      vec2 e=texelFetch(ownerEdges,p,0).rg;
      float under=e.g*(1.0-e.r),alpha=e.r+under;
      if(alpha==0.0)discard;
      color=vec4((vec3(1.0,0.72,0.08)*e.r+vec3(0.025)*under)/alpha,alpha);
      return;
    }
  }
#endif
  if(center>=0.9999) discard;
  uint candidates=3u;
  bool behindSelectedProjection=false;
  // At covered but occluded samples the visible mask has a hole inside the
  // projected geometry. Only its genuine exterior is eligible for dilation.
#if defined(SHARED_VISIBILITY) && defined(MULTIPLE_CLASSES)
  uint footprint=texelFetch(selectedStencil,p,SAMPLE_INDEX).r;
  behindSelectedProjection=(footprint&4u)!=0u;
  if((footprint&8u)!=0u)candidates&=~2u;
#elif !defined(SHARED_VISIBILITY)
  vec2 footprint=texelFetch(selectedSamples,p,SAMPLE_INDEX).rg;
  behindSelectedProjection=footprint.r>=0.0;
#ifdef MULTIPLE_CLASSES
  if(footprint.g>=0.0)candidates&=~2u;
#endif
  if(behindSelectedProjection && footprint.r+5.960465e-8>=1.0-texelFetch(sceneDepth,p,SAMPLE_INDEX).r)discard;
#endif
#ifdef MULTIPLE_CLASSES
  if(behindSelectedProjection && selectionLayers==0)candidates&=~1u;
#else
  if(behindSelectedProjection)candidates&=~1u;
#endif
  // A conservative superset of the circular kernel. Reject only if
  // every intersected tile has exactly zero selected and hover coverage.
  ivec2 radius=ivec2(ceil(3.45*pixelsPerDip));
  if(candidates==0u) discard;
  if(useOccupiedTiles) {
    ivec2 first=max(p-radius,ivec2(0))/8;
    ivec2 last=min(p+radius,regionSize-1)/8;
    uint occupied=0u;
    for(int y=first.y;y<=last.y;++y) for(int x=first.x;x<=last.x;++x)
      occupied|=texelFetch(occupiedTiles,ivec2(x,y),0).r;
    candidates&=occupied;
    if(candidates==0u) discard;
  }
  float depth=texelFetch(sceneDepth,p,SAMPLE_INDEX).r;
  float ring=0.0,contrast=0.0,hover=0.0;
  float pixelDip=1.0/max(pixelsPerDip.x,pixelsPerDip.y);
  for(int y=-radius.y;y<=radius.y;++y) for(int x=-radius.x;x<=radius.x;++x) {
    float distance=length(vec2(x,y)/pixelsPerDip);
    if(distance>3.45) continue;
    vec4 c=coverage(p+ivec2(x,y));
    if((candidates&1u)!=0u && c.r>0.0 && depth+0.000002>=c.g
#ifdef MULTIPLE_CLASSES
       && (!behindSelectedProjection || nearerSelectedLayer(p,ivec2(x,y),depth))
#endif
    ) {
      // Preserve both solid bands in DIPs. Subpixel coverage shapes only
      // their one-DIP outer feathers, with zero displacement at each core.
      vec2 feather=clamp(vec2(distance)-vec2(1.7,2.45),0.0,1.0);
      float inset=(1.0-c.r)*pixelDip;
      vec2 opacity=1.0-smoothstep(vec2(0.0),vec2(1.0),feather+inset*feather*feather*feather);
      ring=max(ring,opacity.x);
      contrast=max(contrast,0.45*opacity.y);
    }
    // Keep the two nearest covered depths independent: a nearer hovered
    // surface must never make an occluded selected neighbor appear visible.
    if((candidates&2u)!=0u && c.b>0.0 && depth+0.000002>=c.a) {
      float edge=0.55*(1.0-smoothstep(0.5,1.5,distance));
      float halo=0.07*pow(max(0.0,1.0-distance/3.0),2.0);
      hover=max(hover,c.b*max(edge,halo));
    }
  }
  float gold=max(ring,hover);
  float under=contrast*(1.0-gold);
  float combined=gold+under;
  // Stencil (shared path) or the exact fallback sample rejects interiors.
  // Multiplying by1-center again would attenuate MSAA edges a second time.
  float alpha=combined;
  if(alpha<=0.0001) discard;
  // Gold over a restrained neutral dark edge, expressed as one straight-alpha
  // composite. Opaque gold stays exactly (1.0,0.72,0.08).
  color=vec4((vec3(1.0,0.72,0.08)*gold+vec3(0.025)*under)/combined,alpha);
}
