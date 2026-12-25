// cipher.glsl — what CipherClock.qml tells both shaders; the same block in the two, or they do not link
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float time;         // s, only for which code each cell shows
    float intro;        // s since the screen locked
    float leaving;      // 0..1 as it unlocks
    float flip;         // 0..1 from the last minute to this one
    float saver;        // 1: only the digits, nothing around them
    float columns;      // cells across the digits
    vec2 size;          // of the item, px
    vec2 cell;          // of one code
    vec2 origin;        // top left of the digits
    vec2 glyph;         // of one character
    vec4 quiet;         // x, y, half width, height: no codes there, text goes on top
    vec4 lit;           // color of the digits
    vec4 code;          // color of the rest
    int r0; int r1; int r2; int r3; int r4; int r5; int r6;      // the rows of the time, a bit per cell
    int p0; int p1; int p2; int p3; int p4; int p5; int p6;      // the ones of the minute before
};
