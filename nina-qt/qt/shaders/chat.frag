// chat.frag: her conversation (Chat.qml, its layer) fading out toward its top, as Live's mask-image over its .chat: nothing
// at its top, whole from "whole" down (parts of its height), 1 - (1 - a)² between (Chat.seen); an open card of hers (cardFrom to cardTo) is not faded.
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float whole;
    float cardFrom;
    float cardTo;
};
layout(binding = 1) uniform sampler2D source;

void main() {
    float y = qt_TexCoord0.y;
    float left = 1.0 - clamp(y / whole, 0.0, 1.0);
    float seen = y >= cardFrom && y < cardTo ? 1.0 : 1.0 - left * left;
    fragColor = texture(source, qt_TexCoord0) * seen * qt_Opacity;
}
