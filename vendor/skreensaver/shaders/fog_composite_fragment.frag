#version 330

uniform sampler2D u_scene;
uniform sampler2D u_bloom;

uniform float u_bloom_strength;

in vec2 uv;

out vec4 fragColor;


void main()
{
    vec3 scene =
        texture(
            u_scene,
            uv
        ).rgb;


    vec3 bloom =
        texture(
            u_bloom,
            uv
        ).rgb;


    vec3 color =
        scene +
        bloom *
        u_bloom_strength;


    // Apply a gentle filmic tone map
    // to preserve detail in bright areas.
    color =
        color /
        (
            color +
            vec3(1.0)
        );


    // Restore a little brightness.
    color =
        pow(
            color,
            vec3(0.90)
        );


    fragColor =
        vec4(
            color,
            1.0
        );
}
