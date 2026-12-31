// face.vert: her head turns (FaceView's grid, 48×80 points over her face). Each point moves with the turn by how far it
// stands in front of her head's axis, read from the persona's depth map (near is white): her nose most, her cheeks
// less, her hair at the sides hardly, and the room behind her and her shoulders not at all; the window's edges stay.
// So her features move over one another as a head's do, not as a picture sliding. The texture stays put on the grid.
#version 440
layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 tc;
layout(location = 1) out vec2 fv;   // where in her film (0..1; outside it in the border)
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float w1; float w2; float w3; float w4;
    float zoom;
    vec2 turn;  // her head's turn: x to the right as one faces the screen, y down; in fractions of the window
    vec2 vis;   // the part of the frame seen (cover)
    vec2 org;   // its corner (FaceView's film: her head always in it)
    vec2 size;  // the window's size in pixels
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
};
layout(binding = 6) uniform sampler2D td;

const float AXIS = 0.45;  // her head's axis, in the map's depth: what is nearer turns with her, what is behind against
void main() {
    vec2 q = qt_MultiTexCoord0;                         // over the quad: her film and its border
    vec2 v = (q * (1.0 + 2.0 * pad) - pad);             // over her film
    vec2 uv = org + ((v - 0.5) / zoom + 0.5) * vis;
    float d = textureLod(td, uv, 0.0).r;
    float her = smoothstep(0.16, 0.4, d);                    // her, not the room (the room is under 0.15 on every map)
    float head = 1.0 - smoothstep(0.56, 0.7, uv.y);          // above her chin: her shoulders stay
    float edge = smoothstep(0.0, 0.08, min(min(v.x, 1.0 - v.x), min(v.y, 1.0 - v.y)));   // the border: none (below 0)
    vec2 shift = turn * (d - AXIS) * her * head * max(edge, 0.0);
    tc = uv;
    fv = v;
    gl_Position = qt_Matrix * vec4(qt_Vertex.xy + shift * size, qt_Vertex.zw);
}
