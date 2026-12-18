#version 450
// Frame generation without a vendor library (vk_fgn.c): the picture half way between the one before and the current one. The replay's motion
// (current pixel -> where it was last frame, camera motion only) places each point at the middle of its way; where the two pictures disagree
// (something that moves by itself, a part that was hidden) the current picture is shown as it is. The HUD, when the game's target without it is known,
// is taken from the current picture as it is.
layout(location = 0) out vec4 outc;
layout(set = 0, binding = 0) uniform sampler2D curT;     // the current picture as shown (display size)
layout(set = 0, binding = 1) uniform sampler2D prevT;    // the one before
layout(set = 0, binding = 2) uniform sampler2D mvT;      // the replay's motion for the current picture (render pixels, at the origin)
layout(set = 0, binding = 3) uniform sampler2D hlCur;    // the game's target without the HUD (curT when unknown)
layout(set = 0, binding = 4) uniform sampler2D hlPrev;
layout(push_constant) uniform PC { vec4 vp; vec4 info; vec4 misc; } pc;   // vp: picture rectangle in pixels; info: target size, render size; misc.x: hudless known, misc.y: shown flipped

vec2 mv_at(vec2 u) {   // u: the picture as shown; the motion is in the game's orientation (bottom up when the picture is shown flipped: misc.y)
    vec2 q = pc.misc.y > 0.5 ? vec2(u.x, 1.0 - u.y) : u;
    ivec2 t = ivec2(clamp(q * pc.info.zw, vec2(0.0), pc.info.zw - 1.0));
    vec2 m = texelFetch(mvT, t, 0).xy / pc.info.zw;
    return pc.misc.y > 0.5 ? vec2(m.x, -m.y) : m;
}

void main() {
    vec2 ext = pc.info.xy;
    vec2 P = gl_FragCoord.xy;
    vec2 uvd = P / ext;
    vec2 u = (P - pc.vp.xy) / pc.vp.zw;
    if (any(lessThan(u, vec2(0.0))) || any(greaterThanEqual(u, vec2(1.0)))) { outc = vec4(0.0, 0.0, 0.0, 1.0); return; }
    vec2 d = mv_at(u);
    vec2 c = u - 0.5 * d;
    d = mv_at(clamp(c, vec2(0.0), vec2(1.0)));
    c = u - 0.5 * d;
    vec2 p = c + d;
    vec2 cd = (pc.vp.xy + c * pc.vp.zw) / ext;
    vec2 pd = (pc.vp.xy + p * pc.vp.zw) / ext;
    bool hl = pc.misc.x > 0.5;
    vec3 a = hl ? texture(hlCur, cd).rgb : texture(curT, cd).rgb;
    vec3 b = hl ? texture(hlPrev, pd).rgb : texture(prevT, pd).rgb;
    vec3 plain = hl ? texture(hlCur, uvd).rgb : texture(curT, uvd).rgb;   // what the motion cannot explain is not blended (that doubles it): the current picture, as it is
    float err = dot(abs(a - b), vec3(1.0 / 3.0));
    bool outside = any(lessThan(c, vec2(0.0))) || any(greaterThan(c, vec2(1.0))) || any(lessThan(p, vec2(0.0))) || any(greaterThan(p, vec2(1.0)));
    vec3 col = mix(mix(b, a, 0.5), plain, outside ? 1.0 : smoothstep(0.08, 0.30, err));
    if (hl) {
        vec3 fin = texture(curT, uvd).rgb;
        vec3 base = texture(hlCur, uvd).rgb;
        if (dot(abs(fin - base), vec3(1.0)) > 0.03) col = fin;
    }
    outc = vec4(col, 1.0);
}
