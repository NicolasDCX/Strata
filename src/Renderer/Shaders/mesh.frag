#version 450

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;

layout(push_constant) uniform FrameConstants {
    mat4 viewProjection;
    vec4 eyePosition;
    vec4 brushSphere;
    vec4 brushColor;    // x: rgba as unorm8x4 bits; yzw: symmetry centre
    uvec4 params;       // x: log2 of the GPU vertex page size (bits 0-7, used by mesh_paged.vert),
                        //    shading mode (bits 8-15: 0 lit, 1 MatCap clay, 2 MatCap satin),
                        //    cursor symmetry axes (bits 16-18: x, y, z)
                        // yzw: inspection light direction as float bits (all 0: editor lighting)
} frame;

layout(location = 0) out vec4 outColor;

const vec3 kClay = vec3(0.62, 0.36, 0.27);
const vec3 kSkyAmbient = vec3(0.22, 0.24, 0.28);
const vec3 kGroundAmbient = vec3(0.10, 0.08, 0.07);
const vec3 kKeyDirection = normalize(vec3(0.45, 0.80, 0.40));

// MatCap: the colour depends only on the normal in view space (x right, y up,
// z towards the viewer), as if a studio light were fixed to the camera. Ridges,
// dents and changes in curvature then read the same way from every angle. The
// two materials are procedural (no texture): a soft key from the upper left,
// wrapped so the terminator is gentle; a weak fill from the lower right; a
// broad highlight; and darker grazing edges that outline the silhouette.
vec3 matcap(vec3 n, uint mode)
{
    const vec3 key = normalize(vec3(-0.40, 0.55, 0.73));
    const vec3 fillDirection = normalize(vec3(0.55, -0.30, 0.78));
    float facing = clamp(n.z, 0.0, 1.0);
    float wrapped = clamp((dot(n, key) + 0.25) / 1.25, 0.0, 1.0);
    float fill = clamp(dot(n, fillDirection), 0.0, 1.0);
    float nh = max(dot(n, normalize(key + vec3(0.0, 0.0, 1.0))), 0.0);
    float edge = mix(0.45, 1.0, smoothstep(0.0, 0.55, facing));

    vec3 base;
    float sheen;
    if (mode == 2u) { // satin: cooler grey, broad sheen plus a tighter highlight
        base = vec3(0.30, 0.31, 0.33);
        sheen = 0.10 * pow(nh, 4.0) + 0.28 * pow(nh, 22.0);
    } else {          // clay: neutral light grey, broad soft highlight
        base = vec3(0.40, 0.38, 0.36);
        sheen = 0.16 * pow(nh, 8.0) + 0.04 * pow(nh, 2.0);
    }
    vec3 color = base * (0.07 + 1.00 * wrapped * wrapped + 0.10 * fill) * edge;
    return color + vec3(sheen) * edge;
}

void main()
{
    vec3 normal = normalize(inNormal);
    vec3 toEye = normalize(frame.eyePosition.xyz - inWorldPosition);

    // Basic diffuse shading: a fixed key light, a camera-attached fill light so
    // the surface relief stays readable from every angle, and hemisphere ambient.
    float key = max(dot(normal, kKeyDirection), 0.0);
    float fill = max(dot(normal, toEye), 0.0);
    vec3 ambient = mix(kGroundAmbient, kSkyAmbient, normal.y * 0.5 + 0.5);
    vec3 color = kClay * (ambient * 0.8 + 0.62 * key + 0.24 * fill);

    // Soft specular highlight from the key light.
    vec3 halfVector = normalize(kKeyDirection + toEye);
    color += vec3(0.16) * pow(max(dot(normal, halfVector), 0.0), 48.0);

    uint shading = (frame.params.x >> 8) & 0xFFu;
    if (shading != 0u) {
        // Camera axes in world space from the view-projection rows: row 0 is
        // along the camera's right, row 1 along its up (negated: Vulkan's clip
        // Y points down), row 3 along its forward (w = view depth).
        mat4 m = frame.viewProjection;
        vec3 right = normalize(vec3(m[0][0], m[1][0], m[2][0]));
        vec3 up = -normalize(vec3(m[0][1], m[1][1], m[2][1]));
        vec3 back = -normalize(vec3(m[0][3], m[1][3], m[2][3]));
        vec3 viewNormal = vec3(dot(normal, right), dot(normal, up), dot(normal, back));
        color = matcap(normalize(viewNormal), shading);
    }

    // Test support: one (grazing) light only, so small relief is visible.
    if ((frame.params.y | frame.params.z | frame.params.w) != 0u) {
        vec3 light = normalize(uintBitsToFloat(frame.params.yzw));
        color = kClay * (0.06 + 1.25 * max(dot(normal, light), 0.0));
    }

    // Brush cursor: the intersection of the brush sphere with the surface,
    // drawn as an anti-aliased ring plus a faint tint of the influence area.
    // With symmetry, its mirror images are drawn too, fainter. The loop's
    // bounds come from push constants, so control flow (and fwidth) is uniform.
    float radius = frame.brushSphere.w;
    if (radius > 0.0) {
        vec4 brushColor = unpackUnorm4x8(floatBitsToUint(frame.brushColor.x));
        uint axes = (frame.params.x >> 16) & 7u;
        vec3 mirrored = 2.0 * frame.brushColor.yzw - frame.brushSphere.xyz;
        float cover = 0.0;
        for (uint mask = 0u; mask < 8u; ++mask) {
            if ((mask & ~axes) != 0u) {
                continue;
            }
            vec3 center = mix(frame.brushSphere.xyz, mirrored, bvec3((mask & 1u) != 0u, (mask & 2u) != 0u, (mask & 4u) != 0u));
            float distanceToBrush = distance(inWorldPosition, center);
            float pixel = max(fwidth(distanceToBrush), 1e-6);
            float ring = 1.0 - smoothstep(pixel * 0.75, pixel * 2.25, abs(distanceToBrush - radius));
            float inside = 1.0 - smoothstep(radius - pixel, radius, distanceToBrush);
            cover = max(cover, (mask == 0u ? 1.0 : 0.55) * max(ring, inside * 0.07));
        }
        color = mix(color, brushColor.rgb, brushColor.a * cover);
    }

    // The swapchain is a UNORM target: encode to display gamma here.
    outColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
