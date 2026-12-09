#version 450
// Registers as the shader conversion lays them out (enhanced/gfx_vk/gfx_device.h): the vertex stage is set 0,
// constant buffer b1 is binding 1.
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(set = 0, binding = 1) uniform Constants { vec4 offset; } b1;
layout(location = 0) out vec4 vertexColor;
layout(location = 1) out vec2 uv;
void main()
{
	gl_Position = vec4(position + b1.offset.xyz, 1.0);
	vertexColor = color;
	uv = position.xy * 0.5 + 0.5;
}
