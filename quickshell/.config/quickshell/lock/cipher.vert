// cipher.vert — Qt's own vertex shader has no "300 es" to pair with cipher.frag, which needs its bit operations
#version 440
#extension GL_GOOGLE_include_directive : enable
layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;
layout(location = 0) out vec2 qt_TexCoord0;
#include "cipher.glsl"
void main() {
    qt_TexCoord0 = qt_MultiTexCoord0;
    gl_Position = qt_Matrix * qt_Vertex;
}
