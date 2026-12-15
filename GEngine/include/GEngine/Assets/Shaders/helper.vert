#version 460
layout(location=0) in vec3 vertexPosition;
layout(location=8) in vec3 vertexColor;
uniform mat4 u_model, u_view, u_projection;
out vec3 color;
void main() { gl_Position = u_projection * u_view * u_model * vec4(vertexPosition, 1.0); color = vertexColor; }
