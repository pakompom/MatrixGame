// MatrixGame - SR2 Planetary battles engine
// Licensed under GPLv2 or any later version; see LICENSE.
// Run sokol-shdc -i Battle.glsl -o Battle.glsl.h --no-log-cmdline -l glsl410:glsl300es:hlsl5:metal_macos:metal_ios:metal_sim

@block vertex_common
layout(binding=0) uniform model {
    mat4 worldView;
    mat4 projection;
    vec4 viewport;
    vec4 attributes;             // pre-transformed, color, normal, GL clip depth
    vec4 lightDir;
    vec4 lightColor;
    vec4 ambient;
    vec4 texcoord[6];           // uv source, transform, flip, enabled
    vec4 uvPlanes[12];
};

in vec4 position;
in vec3 normal;
in vec4 color;
in vec3 uv0;
in vec2 uv1;

out vec4 diffuse;
out vec2 tex0;
out float eyeDepth;

vec2 uv(int stage, vec3 n, vec3 refl) {
    vec4 mode = texcoord[stage];
    if (mode.w == 0.0) return vec2(0);
    vec3 inputCoord = mode.x == 0.0 ? vec3(uv0.xy, 1)
                    : mode.x == 1.0 ? vec3(uv1, 1)
                    : mode.x == 2.0 ? n : mode.x == 3.0 ? refl : uv0;
    vec2 st = inputCoord.xy;
    if (mode.y != 0.0) {
        st = vec2(dot(uvPlanes[stage*2], vec4(inputCoord, 1)),
                  dot(uvPlanes[stage*2+1], vec4(inputCoord, 1)));
    }
    if (mode.z != 0.0) st.y = 1.0 - st.y;
    return st;
}

void transformVertex(out vec3 n, out vec3 refl) {
    vec4 eye = worldView * vec4(position.xyz, 1);
    vec4 clip = projection * eye;
    if (attributes.x != 0.0) {
        // Original XYZRHW coordinates are absolute framebuffer pixels.
        vec2 st = (position.xy - viewport.xy) / viewport.zw;
        float w = position.w > 0.0 ? 1.0 / position.w : 1.0;
        clip = vec4(st * vec2(2,-2) + vec2(-1,1), position.z, 1) * w;
    }
    eyeDepth = clip.w;
    // In the original rasterizer pixel centers are at integer coordinates.
    clip.xy += vec2(1,-1) * clip.w / viewport.zw;
    if (attributes.w != 0.0) clip.z = 2.0 * clip.z - clip.w;
    gl_Position = clip;
    gl_PointSize = 1.0;

    n = attributes.z > 0.0 ? transpose(inverse(mat3(worldView))) * normal : vec3(0,0,1);
    if (attributes.z > 1.0) n = normalize(n);
    refl = reflect(normalize(eye.xyz), n);
    diffuse = attributes.y != 0.0 ? color.bgra : vec4(1);
    if (lightDir.w != 0.0) {
        vec3 lighting = ambient.rgb + lightColor.rgb * max(0.0, dot(n, -lightDir.xyz));
        diffuse = clamp(vec4(lighting * diffuse.rgb, lightColor.a * diffuse.a), 0.0, 1.0);
    }
    tex0 = uv(0, n, refl);
}
@end

@vs simple_vs
@include_block vertex_common
void main() {
    vec3 n, refl;
    transformVertex(n, refl);
}
@end

@vs battle_vs
@include_block vertex_common
out vec2 tex1;
out vec2 tex2;
out vec2 tex3;
out vec2 tex4;
out vec2 tex5;
void main() {
    vec3 n, refl;
    transformVertex(n, refl);
    tex1 = uv(1, n, refl);
    tex2 = uv(2, n, refl);
    tex3 = uv(3, n, refl);
    tex4 = uv(4, n, refl);
    tex5 = uv(5, n, refl);
}
@end

// R8 is both filterable and renderable on all battle backends. Restore
// the original A8 sample before applying any color or alpha operation.
@block sample_channels
vec4 readColor(vec4 sampleValue, int slot, float masks) {
    return (int(masks) & (1 << slot)) != 0 ? vec4(1,1,1,sampleValue.r) : sampleValue;
}
@end

@fs battle_fs
@include_block sample_channels
layout(binding=1) uniform material {
    vec4 factor;
    vec4 fogColor;
    vec4 controls;              // stage count, alpha cutoff, fog start, reciprocal fog range
    vec4 channels;              // A8 sampler bitset, A8 target
    vec4 rgbOps[8];             // op, arg1, arg2, write to temporary
    vec4 alphaOps[8];           // op, arg1, arg2, mip bias
};
layout(binding=0) uniform texture2D texture0;
layout(binding=1) uniform texture2D texture1;
layout(binding=2) uniform texture2D texture2;
layout(binding=3) uniform texture2D texture3;
layout(binding=4) uniform texture2D texture4;
layout(binding=5) uniform texture2D texture5;
layout(binding=0) uniform sampler sampler0;
layout(binding=1) uniform sampler sampler1;
layout(binding=2) uniform sampler sampler2;
layout(binding=3) uniform sampler sampler3;
layout(binding=4) uniform sampler sampler4;
layout(binding=5) uniform sampler sampler5;

in vec4 diffuse;
in vec2 tex0;
in float eyeDepth;
in vec2 tex1;
in vec2 tex2;
in vec2 tex3;
in vec2 tex4;
in vec2 tex5;
out vec4 fragColor;

// Separate bindings avoid dynamically indexed samplers on GLES3 and WebGL2.
vec4 sampleStage(int i, float bias) {
    if (i == 0) return texture(sampler2D(texture0,sampler0), tex0, bias);
    if (i == 1) return texture(sampler2D(texture1,sampler1), tex1, bias);
    if (i == 2) return texture(sampler2D(texture2,sampler2), tex2, bias);
    if (i == 3) return texture(sampler2D(texture3,sampler3), tex3, bias);
    if (i == 4) return texture(sampler2D(texture4,sampler4), tex4, bias);
    if (i == 5) return texture(sampler2D(texture5,sampler5), tex5, bias);
    return vec4(1);
}

// Argument and operation IDs are shared with Draw.hpp.
vec4 arg(int id, vec4 tex, vec4 current, vec4 temp) {
    int index = id & 15;
    vec4 v = index == 0 ? diffuse : index == 1 ? current : index == 2 ? tex : index == 3 ? factor : temp;
    return id >= 16 ? vec4(1) - v : v;
}

vec4 combine(vec4 op, vec4 tex, vec4 current, vec4 temp) {
    vec4 a = arg(int(op.y), tex, current, temp);
    vec4 b = arg(int(op.z), tex, current, temp);
    int kind = int(op.x);
    if (kind == 2) return a;
    if (kind == 3) return b;
    if (kind == 4) return a*b;
    if (kind == 5) return 2.0*a*b;
    if (kind == 6) return a+b;
    if (kind == 7) return a-b;
    if (kind == 8) return mix(b,a,tex.a);
    if (kind == 9) return mix(b,a,current.a);
    if (kind == 10) return mix(b,a,factor.a);
    return current;
}

void main() {
    vec4 current = diffuse;
    vec4 temp = vec4(0);
    for (int i=0; i<int(controls.x); ++i) {
        vec4 tex = readColor(sampleStage(i, alphaOps[i].w), i, channels.x);
        vec4 rgb = combine(rgbOps[i], tex, current, temp);
        float a = combine(alphaOps[i], tex, current, temp).a;
        vec4 result = clamp(vec4(rgb.rgb, a), 0.0, 1.0);
        if (rgbOps[i].w != 0.0) temp = result;
        else current = result;
    }
    if (current.a < controls.y) discard;
    float fog = clamp((eyeDepth-controls.z)*controls.w, 0.0, 1.0);
    fragColor = vec4(mix(current.rgb, fogColor.rgb, fog), current.a);
    if (channels.y != 0.0) fragColor.r = current.a;
}
@end
@program battle battle_vs battle_fs

// Single-texture draws with optional color and tint modulation. Keep the
// multiply-only path free of loops and indirect sampling on mobile GPUs.
@block compact_material
@include_block sample_channels
layout(binding=1) uniform compact {
    vec4 tint;
    vec4 fog;
    vec4 params;
    vec4 mask;
    vec4 channels;             // A8 sampler bitset, A8 target
};
layout(binding=0) uniform texture2D texture0;
layout(binding=0) uniform sampler sampler0;

in vec4 diffuse;
in vec2 tex0;
in float eyeDepth;
out vec4 fragColor;

vec4 sampleBase(float bias) {
    return readColor(texture(sampler2D(texture0,sampler0), tex0, bias), 0, channels.x);
}

void outputColor(vec4 current) {
    if (current.a < params.y) discard;
    float amount = clamp((eyeDepth-params.z)*params.w, 0.0, 1.0);
    fragColor = vec4(mix(current.rgb, fog.rgb, amount), current.a);
    if (channels.y != 0.0) fragColor.r = current.a;
}
@end

@fs simple_fs
@include_block compact_material
void main() {
    vec4 tex = sampleBase(params.x);
    outputColor(tint * mix(vec4(1), tex, mask.xxxy) * mix(vec4(1), diffuse, mask.zzzw));
}
@end
@program simple simple_vs simple_fs

// Layered surfaces use direct texture reads instead of the full combiner.
// The mode is uniform for a draw, so implicit texture gradients stay valid.
@fs surface_fs
@include_block compact_material
layout(binding=1) uniform texture2D texture1;
layout(binding=1) uniform sampler sampler1;
layout(binding=2) uniform texture2D texture2;
layout(binding=2) uniform sampler sampler2;
in vec2 tex1;
in vec2 tex2;
in vec2 tex3;
in vec2 tex4;
in vec2 tex5;

vec3 water(vec3 base, vec4 reflection) {
    return mix(min(2.0 * base * diffuse.rgb, vec3(1)), reflection.rgb, reflection.a);
}

void main() {
    vec4 a = sampleBase(mask.x);
    vec4 b = readColor(texture(sampler2D(texture1,sampler1), tex1, mask.y), 1, channels.x);
    int mode = int(params.x);
    if (mode == 1) {
        outputColor(vec4(b.rgb, a.a));
    } else if (mode == 2) {
        outputColor(vec4(water(a.rgb, b), diffuse.a));
    } else {
        vec4 c = readColor(texture(sampler2D(texture2,sampler2), tex2, mask.z), 2, channels.x);
        if (mode == 3) {
            outputColor(vec4(water(b.rgb, c), a.a));
        } else {
            vec3 lit = c.rgb * diffuse.rgb * tint.rgb;
            outputColor(vec4(min(lit + a.rgb * b.rgb, vec3(1)), c.a));
        }
    }
}
@end
@program surface battle_vs surface_fs
