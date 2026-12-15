#version 450 core
layout(binding=0) uniform sampler2D src;
layout(location=0) out vec4 color;
void main(){
    vec2 center=2.0*gl_FragCoord.xy, texel=1.0/vec2(textureSize(src,0));
    #define TAP(x,y) textureLod(src,(center+vec2(x,y))*texel,0).rgb
    vec3 wide=TAP(-2,-2)+TAP(2,-2)+TAP(-2,2)+TAP(2,2);
    vec3 crossTaps=TAP(0,-2)+TAP(-2,0)+TAP(2,0)+TAP(0,2);
    vec3 inner=TAP(-1,-1)+TAP(1,-1)+TAP(-1,1)+TAP(1,1);
    color=vec4(wide*(1.0/32.0)+crossTaps*(1.0/16.0)+(TAP(0,0)+inner)*(1.0/8.0),1);
}
