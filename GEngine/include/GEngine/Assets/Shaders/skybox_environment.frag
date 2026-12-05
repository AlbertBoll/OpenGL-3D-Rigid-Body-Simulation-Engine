#version 460

in vec3 uv;
layout(location = 0) out vec4 out_color;


//out vec4 out_color;

uniform samplerCube u_skyBoxDay;
uniform vec4 geSkyDisplay = vec4(1.0, 0.0, 1.0, 0.0);

void main()
{
	vec3 direction = vec3(geSkyDisplay.x * uv.x - geSkyDisplay.y * uv.z, uv.y,
                          geSkyDisplay.y * uv.x + geSkyDisplay.x * uv.z);
    vec3 radiance = texture(u_skyBoxDay, direction).rgb * geSkyDisplay.z;
    vec3 color = geSkyDisplay.w < 0.0 ? clamp(radiance, vec3(0.0), vec3(65504.0)) : geSkyDisplay.w > 0.5
        ? mix(1.055 * pow(radiance, vec3(1.0 / 2.4)) - 0.055, 12.92 * radiance, lessThanEqual(radiance, vec3(0.0031308)))
        : pow(radiance, vec3(1.0 / 2.2));


	//out_color =  texture(u_skyBoxDay, uv);
	out_color =  vec4(color, 1.0f);

}
