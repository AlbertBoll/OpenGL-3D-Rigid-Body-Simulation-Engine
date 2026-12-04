#version 460 core
layout(location=0) out vec4 result;
uniform vec2 extent;
void main(){
    const float pi=3.141592653589793;
    vec2 uv=gl_FragCoord.xy/extent;
    float nv=uv.x,a=uv.y*uv.y,a2=a*a;
    vec3 v=vec3(sqrt(max(0,1-nv*nv)),0,nv);
    vec2 sum=vec2(0);
    for(uint i=0u;i<256u;++i){
        float phi=2*pi*float(i)/256,u=float(bitfieldReverse(i))*2.3283064365386963e-10;
        float nh=sqrt((1-u)/(1+(a2-1)*u)),s=sqrt(max(0,1-nh*nh));
        vec3 h=vec3(s*cos(phi),s*sin(phi),nh);
        float vh=max(dot(v,h),0),nl=2*vh*nh-nv;
        if(nl<=0)continue;
        float gv=nl*sqrt(a2+(1-a2)*nv*nv),gl=nv*sqrt(a2+(1-a2)*nl*nl);
        float visibility=(2*nl*vh)/(max(gv+gl,1e-7)*max(nh,1e-7));
        float fc=pow(1-vh,5);
        sum+=vec2(1-fc,fc)*visibility;
    }
    result=vec4(sum/256,0,1);
}
