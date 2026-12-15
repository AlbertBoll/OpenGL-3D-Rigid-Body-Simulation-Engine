#version 450 core
layout(location=0) in vec3 position;
layout(location=1) in vec4 color;
uniform mat4 u_viewProjection;
out vec4 lineColor;
void main(){ gl_Position=u_viewProjection*vec4(position,1); lineColor=color; }
