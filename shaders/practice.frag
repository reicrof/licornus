#version 450
layout(location=0) in vec2 uv;
layout(location=0) out vec4 pixel;
layout(set=2,binding=0) uniform sampler2D previous;
layout(set=3,binding=0,std140) uniform Practice { vec4 rect; } practice;
void main() {
    vec2 p=(uv-practice.rect.xy)/practice.rect.zw;
    pixel = all(greaterThanEqual(p,vec2(0))) && all(lessThanEqual(p,vec2(1)))
        ? texture(previous,p) : vec4(0.025,0.028,0.04,1);
}
