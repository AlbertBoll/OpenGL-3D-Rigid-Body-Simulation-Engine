#version 450 core
in vec3 color;
layout(location=0) out vec4 FragColor;
uniform vec4 baseColor;
void main() { FragColor = vec4(baseColor.rgb, 1.0); }
