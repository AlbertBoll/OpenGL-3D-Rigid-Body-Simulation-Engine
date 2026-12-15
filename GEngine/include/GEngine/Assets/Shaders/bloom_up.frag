#version 450 core
#include "tent.glsl"

layout(binding=0) uniform sampler2D src;
layout(location=0) uniform float radius;
layout(location=1) uniform float weight;
layout(location=0) out vec4 color;
void main(){color=vec4(tent(src,gl_FragCoord.xy*0.5,radius),weight);}
