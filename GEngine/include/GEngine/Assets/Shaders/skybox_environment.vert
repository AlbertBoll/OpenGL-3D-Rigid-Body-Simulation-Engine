#version 460

layout(location=0) in vec3 position;

out vec3 uv;

uniform mat4 u_model;
uniform mat4 u_view;
uniform mat4 u_projection;


void main()
{
    if (u_projection[3][3] == 1.0) {
        // Every orthographic background ray samples the same direction at infinity.
        uv = inverse(mat3(u_view * u_model)) * vec3(0, 0, -1);
        gl_Position = vec4(position.xy, -position.z, -position.z);
    } else {
        uv = position;
        vec4 pos = u_projection * u_view * u_model * vec4(position, 1.0);
        gl_Position = pos.xyww;
    }
	

}
