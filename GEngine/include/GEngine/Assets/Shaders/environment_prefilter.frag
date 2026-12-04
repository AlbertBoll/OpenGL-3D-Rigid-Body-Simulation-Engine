#version 460 core
layout(location=0) out vec4 result;
layout(binding=1) uniform samplerCube sky;
uniform int face,mode;
uniform float roughness;
uniform vec2 extent;
const float pi=3.141592653589793;
vec3 direction(int s,vec2 p){
    if(s==0)return vec3(1,-p.y,-p.x);if(s==1)return vec3(-1,-p.y,p.x);
    if(s==2)return vec3(p.x,1,p.y);if(s==3)return vec3(p.x,-1,-p.y);
    if(s==4)return vec3(p.x,-p.y,1);return vec3(-p.x,-p.y,-1);
}
void main(){
    vec3 n=normalize(direction(face,2*gl_FragCoord.xy/extent-1));
    if(mode==1 && roughness==0){result=vec4(textureLod(sky,n,0).rgb,1);return;}
    vec3 x=normalize(cross(abs(n.y)<.99?vec3(0,1,0):vec3(1,0,0),n)),y=cross(n,x);
    uint count=mode==0?64u:128u;
    float a=roughness*roughness,a2=a*a;
    float base=float(textureSize(sky,0).x),texelAngle=4*pi/(6*base*base);
    vec3 sum=vec3(0);float weight=0;
    for(uint i=0u;i<count;++i){
        float phi=2*pi*float(i)/float(count),u=float(bitfieldReverse(i))*2.3283064365386963e-10;
        float z=mode==0?sqrt(1-u):sqrt((1-u)/(1+(a2-1)*u));
        vec3 v=(x*cos(phi)+y*sin(phi))*sqrt(max(0,1-z*z))+n*z;
        vec3 l=mode==0?v:reflect(-n,v);
        float w=mode==0?1:max(dot(n,l),0);
        if(w<=0)continue;
        float t=z*z*(a2-1)+1;
        float pdf=mode==0?z/pi:a2/(4*pi*t*t);
        float lod=max(0,.5*log2(1/(float(count)*max(pdf,1e-8)*texelAngle)));
        sum+=textureLod(sky,l,lod).rgb*w;weight+=w;
    }
    result=vec4(sum/max(weight,1e-6),1);
}
