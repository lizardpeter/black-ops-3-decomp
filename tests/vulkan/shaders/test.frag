#version 450
// The pixel stage is set 1: b2 at binding 2, s0 at binding 16, t3 at binding 32 + 3.
layout(location = 0) in vec4 vertexColor;
layout(location = 1) in vec2 uv;
layout(set = 1, binding = 2) uniform Constants { vec4 tint; } b2;
layout(set = 1, binding = 16) uniform sampler s0;
layout(set = 1, binding = 35) uniform texture2D t3;
layout(location = 0) out vec4 outColor;
void main()
{
	outColor = vertexColor * b2.tint * texture(sampler2D(t3, s0), uv);
}
