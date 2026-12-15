#version 450 core
in float height;layout(location=0) uniform vec3 bottomColor;layout(location=1) uniform vec3 topColor;
layout(location=2) uniform bool linearHdr;
layout(location=0) out vec4 color;void main(){
    vec3 c=mix(bottomColor,topColor,clamp(height,0.0,1.0));
    if(linearHdr)c=mix(pow((c+.055)/1.055,vec3(2.4)),c/12.92,lessThanEqual(c,vec3(.04045)));
    color=vec4(c,1);}
