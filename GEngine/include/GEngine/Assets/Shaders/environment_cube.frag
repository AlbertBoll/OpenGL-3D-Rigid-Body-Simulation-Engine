#version 460 core
layout(location=0) out vec4 result;
layout(binding=0) uniform sampler2D panorama;
layout(binding=1) uniform samplerCube cubeImage;
layout(binding=2) uniform sampler2D brdf;
uniform int mode,face,level;
uniform vec2 extent;
uniform float gain;
uniform vec3 sourceGain=vec3(1.);
uniform vec2 previewCenter;
uniform float previewZoom;
const float pi=3.141592653589793;
vec3 rgbeTexel(ivec2 at,ivec2 size){
    at=ivec2(at.x<0?size.x-1:at.x>=size.x?0:at.x,clamp(at.y,0,size.y-1));
    vec4 pixel=round(texelFetch(panorama,at,0)*255.0);
    return pixel.a==0.0?vec3(0):pixel.rgb*exp2(pixel.a-136.0)*sourceGain;
}
// Interpolate linear radiance, never encoded mantissas or exponents.
vec3 sourceRadiance(vec2 uv){
    ivec2 size=textureSize(panorama,0);
    vec2 pos=uv*size-0.5;
    ivec2 lo=ivec2(floor(pos));vec2 w=fract(pos);
    return mix(mix(rgbeTexel(lo,size),rgbeTexel(lo+ivec2(1,0),size),w.x),
               mix(rgbeTexel(lo+ivec2(0,1),size),rgbeTexel(lo+ivec2(1),size),w.x),w.y);
}
vec3 cubeDirection(int side,vec2 p) {
    if(side==0)return vec3(1,-p.y,-p.x);
    if(side==1)return vec3(-1,-p.y,p.x);
    if(side==2)return vec3(p.x,1,p.y);
    if(side==3)return vec3(p.x,-1,-p.y);
    if(side==4)return vec3(p.x,-p.y,1);
    return vec3(-p.x,-p.y,-1);
}
void main(){
    vec2 uv=gl_FragCoord.xy/extent;
    if(mode==5){result=vec4(sourceRadiance(uv)*gain,1);return;}
    if(mode==0){
        vec3 n=normalize(cubeDirection(face,2*uv-1));
        vec2 latlong=vec2(atan(n.z,n.x)/(2*pi)+.5,acos(clamp(n.y,-1,1))/pi);
        result=vec4(sourceRadiance(latlong)*gain,1);
        return;
    }
    if(mode==4){result=vec4(textureLod(brdf,uv,0).rg,0,1);return;}
    vec3 n;
    if(mode==7){
        float x=uv.x*6;
        n=cubeDirection(clamp(int(x),0,5),vec2(fract(x),1-uv.y)*2-1);
    }else if(mode==2){
        vec2 grid=vec2(uv.x*3,(1-uv.y)*2);
        n=cubeDirection(clamp(int(grid.x)+3*int(grid.y),0,5),fract(grid)*2-1);
    }else{
        float a=(uv.x-.5)*2*pi,b=(uv.y-.5)*pi;
        n=vec3(cos(b)*cos(a),sin(b),cos(b)*sin(a));
    }
    vec2 inspectUV=previewCenter+(vec2(uv.x,1-uv.y)-0.5)/max(previewZoom,1.0);
    vec3 linear=mode==8?sourceRadiance(inspectUV):mode==6?textureLod(panorama,inspectUV,0).rgb:textureLod(cubeImage,n,float(level)).rgb;
    vec3 c=max(vec3(0),linear*gain);
    // Display transform applies to the inspector only. Derived products remain linear.
    c=c/(1+c);
    result=vec4(mix(1.055*pow(c,vec3(1.0/2.4))-.055,12.92*c,lessThanEqual(c,vec3(.0031308))),1);
}
