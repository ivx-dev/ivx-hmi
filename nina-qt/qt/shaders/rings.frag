// rings.frag: her mask averaged on rings, drawn once per persona and layout into a texture (FaceView's rings) that
// face.frag reads with one tap each: red, the ring of 6 texels (near her contour from inside it falls under 1); green,
// her glow (rings of 28 and 60); blue, the ring of 10 that face.frag moves away from her light for her shadow. Nothing
// here moves with her head or her light: the rings follow her film, her features move over them by face.vert's grid,
// as they did when face.frag drew them each frame, 41 taps a pixel and 45 ms a frame on the car's GPU (1 Jan 2027).
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float zoom;   // her zoom at rest: her breathing (FaceView's frames) would draw this again each frame
    vec2 vis;
    vec2 org;
    vec2 pad;
    vec2 texel;
};
layout(binding = 1) uniform sampler2D td;

bool inFilm(vec2 p) { return p.x >= 0.0 && p.x <= 1.0 && p.y >= 0.0 && p.y <= 1.0; }
float dep(vec2 uv) { return texture(td, uv).r; }
// as face.frag's herAt: her, not the room; at some maps' top outer corners more depth is asked of her
float herAt(vec2 uv, vec2 f) {
    float corner = (1.0 - smoothstep(0.05, 0.3, f.y)) * smoothstep(0.28, 0.45, abs(f.x - 0.5));
    float lo = 0.16 + 0.12 * corner;
    return inFilm(f) ? smoothstep(lo, lo + 0.24, dep(uv)) : 0.0;
}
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
    vec2 v = qt_TexCoord0 * (1.0 + 2.0 * pad) - pad;            // over her film, as face.vert's
    vec2 uv = org + ((v - 0.5) / zoom + 0.5) * vis;
    fragColor = vec4(ring(uv, v, 6.0), ring(uv, v, 28.0) * 0.6 + ring(uv, v, 60.0) * 0.4, ring(uv, v, 10.0), 1.0);
}
