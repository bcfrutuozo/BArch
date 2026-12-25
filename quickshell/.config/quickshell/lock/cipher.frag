// cipher.frag — the clock drawn by pairs of hex digits that never stop changing (CipherClock.qml), one draw per
// monitor. Quickshell loads the compiled copy; after a change:
//   for s in frag vert; do /usr/lib/qt6/bin/qsb --glsl "300 es,150" -o cipher.$s.qsb cipher.$s; done
#version 440
#extension GL_GOOGLE_include_directive : enable
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
#include "cipher.glsl"
layout(binding = 1) uniform sampler2D glyphs;                    // 0-F across; regular above, bold below

float hash(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
float bit(int row, int x) { return float((row >> x) & 1); }

void main() {
    vec2 at = qt_TexCoord0 * size - origin;
    vec2 id = floor(at / cell);
    int x = int(id.x), y = int(id.y);
    float now = 0.0, before = 0.0;
    if (x >= 0 && x < int(columns) && y >= 0 && y < 7) {
        now = bit(y == 0 ? r0 : y == 1 ? r1 : y == 2 ? r2 : y == 3 ? r3 : y == 4 ? r4 : y == 5 ? r5 : r6, x);
        before = bit(y == 0 ? p0 : y == 1 ? p1 : y == 2 ? p2 : y == 3 ? p3 : y == 4 ? p4 : y == 5 ? p5 : p6, x);
    }
    float turn = clamp(flip * 2.0 - hash(vec3(id, 7.0)), 0.0, 1.0);           // each cell in its own moment
    float on = mix(before, now, turn);
    float far = length(vec2((id.x - columns * 0.5) / 22.0, (id.y - 3.0) / 11.0));

    float born = clamp((intro - far * 0.35) * 4.0, 0.0, 1.0);
    float settled = clamp((intro - 0.45 - id.x * 0.022) * 4.0, 0.0, 1.0);
    float gone = 1.0 - clamp(leaving * 2.2 - far * 0.8, 0.0, 1.0);

    // which code: a new one now and then, all the time while the digits are being found
    float busy = max(on * (1.0 - settled), 1.0 - abs(turn * 2.0 - 1.0));
    float every = busy > 0.05 ? 0.08 : (on > 0.5 ? 1.1 : 1.7) * (0.5 + hash(vec3(id, 3.0)));
    float step_ = floor(time / every + hash(vec3(id, 5.0)) * 9.0);
    vec2 in_ = at - id * cell - (cell - vec2(glyph.x * 2.0, glyph.y)) * 0.5;
    float ink = 0.0;
    if (in_.x >= 0.0 && in_.x < glyph.x * 2.0 && in_.y >= 0.0 && in_.y < glyph.y) {
        float second = step(glyph.x, in_.x);
        float digit = floor(hash(vec3(id * 1.7 + second * 31.0, step_)) * 16.0);
        vec2 uv = vec2((digit + (in_.x - second * glyph.x) / glyph.x) / 16.0, (in_.y / glyph.y + (on > 0.5 ? 1.0 : 0.0)) * 0.5);
        ink = texture(glyphs, uv).a;
    }

    float around = (1.0 - saver) * max(0.12, 0.62 - 0.50 * far) * (1.0 - 0.45 * settled);
    vec2 q = abs(vec2(at.x + origin.x - quiet.x, at.y + origin.y - quiet.y - quiet.w * 0.5)) - vec2(quiet.z, quiet.w * 0.5);
    around *= smoothstep(0.0, cell.x * 2.0, max(q.x, q.y));
    float digits = 0.12 + 0.88 * settled;
    float a = mix(around, digits, on) * born * gone * ink;
    vec3 color = mix(code.rgb, lit.rgb, on);
    fragColor = vec4(color * a, a) * qt_Opacity;
}
