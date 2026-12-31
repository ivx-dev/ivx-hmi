// face.frag: her face's frames on face.vert's grid: the base and the four overlays (talk-a, talk-b, blink, smile) with
// their crossfade weights (nina-card.js gl3d's mix). Each overlay differs from the base only at its patch: the
// differences add.
#version 440
layout(location = 0) in vec2 tc;
layout(location = 1) in vec2 fv;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float w1; float w2; float w3; float w4;
    float zoom;
    vec2 turn;
    vec2 vis;
    vec2 org;
    vec2 size;
    vec2 pad;   // the border around her film that this quad also covers, in fractions of the film (the scheme)
    vec2 light; // her light's direction on the screen (x right, y down), moved against her head's turn
    vec2 texel; // one texel of her depth map
    vec4 bg;    // the scheme: the ground where her room was
    vec4 rimColor;
    vec4 glowColor;
    float rimIntensity;
    float glowAmount;
    float shadowOpacity;
    float exposure;
    float bottomFade;
    float lit;  // 1: the scheme's passes; 0: her portrait as before (no scheme)
    float tilt; // her head's lean, radians, about the base of her neck (face.vert)
};
layout(binding = 1) uniform sampler2D t0;
layout(binding = 2) uniform sampler2D t1;
layout(binding = 3) uniform sampler2D t2;
layout(binding = 4) uniform sampler2D t3;
layout(binding = 5) uniform sampler2D t4;
layout(binding = 6) uniform sampler2D td;

// The scheme (lit 1): her room gives way to the scheme's ground; behind her a warm or cool glow and a soft shadow; her
// face's volume from her depth map, and a rim light on her outer contour only (hair, shoulders; never her nose, lips or
// eyes); her lower part dissolves into the ground. Normals come from the depth map; the light moves against her turn.
bool inFilm(vec2 p) { return p.x >= 0.0 && p.x <= 1.0 && p.y >= 0.0 && p.y <= 1.0; }
// texture(), never textureLod, in a fragment shader: GLSL ES 100 (the car's GLES) has it only by an extension the car
// does not offer (ivx-image, 31 Dec: no face drawn); her depth map has no mipmaps, so it is the same level 0
float dep(vec2 uv) { return texture(td, uv).r; }
// her, not the room: the room is under 0.15 on most of a map, but some maps' top outer corners reach 0.23 (graphite,
// sketch) and kept a light patch of their paper there (ivx-image, 31 Dec): there more depth is asked of her
float herAt(vec2 uv, vec2 f) {
    float corner = (1.0 - smoothstep(0.05, 0.3, f.y)) * smoothstep(0.28, 0.45, abs(f.x - 0.5));
    float lo = 0.16 + 0.12 * corner;
    return inFilm(f) ? smoothstep(lo, lo + 0.24, dep(uv)) : 0.0;
}
// her mask averaged on a ring of radius r texels (8 taps): near her contour from inside it falls under 1
float ring(vec2 uv, vec2 f, float r) {
    float s = 0.0;
    for (int i = 0; i < 8; i++) {
        float a = 6.2831853 * float(i) / 8.0;
        vec2 o = vec2(cos(a), sin(a)) * texel * r;
        s += herAt(uv + o, f + o / vis * zoom);
    }
    return s / 8.0;
}

void main() {
    vec4 c = texture(t0, tc);
    vec4 o = c + w1 * (texture(t1, tc) - c) + w2 * (texture(t2, tc) - c)
               + w3 * (texture(t3, tc) - c) + w4 * (texture(t4, tc) - c);
    if (lit < 0.5) { fragColor = vec4(clamp(o.rgb, 0.0, 1.0), 1.0) * qt_Opacity; return; }

    // no rectangle: her picture's sides soften into the ground where her shoulders meet them, and her glow and shadow
    // fade out before the quad's outer edge (revisor, 31 Dec: "the edge of her picture as a rectangle on the right")
    float sides = smoothstep(0.0, 0.04, fv.x) * smoothstep(0.0, 0.04, 1.0 - fv.x);
    vec2 toEdge = min(fv + pad, 1.0 + pad - fv);                 // to the quad's edge, in film fractions
    float reach = smoothstep(0.0, max(pad.x, 0.001), toEdge.x);  // the sides only: her top is the panel's, her bottom fades
    float her = herAt(tc, fv) * sides;
    vec2 e = texel * 2.0;
    float dx = dep(tc + vec2(e.x, 0.0)) - dep(tc - vec2(e.x, 0.0));
    float dy = dep(tc + vec2(0.0, e.y)) - dep(tc - vec2(0.0, e.y));
    vec3 N = normalize(vec3(-dx * 8.0, -dy * 8.0, 1.0));       // screen y down: a nearer part below faces down
    vec3 L = normalize(vec3(light, 0.3));
    float near = ring(tc, fv, 6.0);                             // under 1 near her contour
    float silhouette = her * (1.0 - smoothstep(0.6, 0.98, near));       // her outer contour alone
    // k*k*k, no power function: where her depth is flat k is 0, and a GLES driver may compute a power as
    // exp2(3*log2(0)), not-a-number, drawn black (revisor, 31 Dec)
    float k = 1.0 - clamp(N.z, 0.0, 1.0);
    float fresnel = k * k * k;
    // the contour's own side: from her inside to her outside (her mask's slope), turned toward her light or away
    vec2 out2 = vec2(herAt(tc - vec2(texel.x * 4.0, 0.0), fv) - herAt(tc + vec2(texel.x * 4.0, 0.0), fv),
                     herAt(tc - vec2(0.0, texel.y * 4.0), fv) - herAt(tc + vec2(0.0, texel.y * 4.0), fv));
    float side = length(out2) > 0.01 ? max(dot(normalize(out2), normalize(L.xy)), 0.0) : 0.0;
    float directional = 0.25 + 0.75 * max(side, max(dot(N, L), 0.0));
    vec3 rim = rimColor.rgb * (0.6 + fresnel) * directional * rimIntensity * silhouette * 1.6;
    float volume = 1.0 + 0.10 * (dot(N, L) - 0.2) * her * (1.0 - silhouette);   // her skin's own colour kept
    vec3 portrait = clamp(o.rgb, 0.0, 1.0) * exposure * volume + rim;

    float halo = ring(tc, fv, 28.0) * 0.6 + ring(tc, fv, 60.0) * 0.4;           // her shape, spread wide
    vec2 drop = vec2(-light.x, -light.y) * texel * 26.0;                        // her shadow away from her light
    float shade = ring(tc - drop, fv - drop / vis * zoom, 10.0);
    vec3 ground = bg.rgb * (1.0 - shadowOpacity * shade * reach) + glowColor.rgb * glowAmount * halo * reach * (1.0 - shade * 0.5);

    vec3 col = mix(ground, portrait, her);
    col = mix(col, bg.rgb, smoothstep(1.0 - bottomFade, 1.0, fv.y));            // her lower part into the ground
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0) * qt_Opacity;
}
