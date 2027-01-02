// Smoke and mist in front of what is being drawn: see smoke_march.comp and fog.comp. Needs frame.glsl first.
layout(set = 0, binding = 24) uniform texture2DArray smokePicture;  // for each eye: the light of the smoke; where it is; the mist
layout(set = 0, binding = 20) uniform sampler smokeEdge;

// As much mist as lies between the eye and a place this far away, in metres of it at its thickest.
float mistBetween(float height, vec3 way, float dist) {
    float rise = way.y * frame.fog.y, k = clamp(rise * dist, -12.0, 60.0);
    return exp(-max(height, 0.0) * frame.fog.y) * (abs(k) < 0.01 ? dist : (1.0 - exp(-k)) / rise);
}
// What it hides, and its colour. It is thicker in some places than in others, and brighter where the sun gets in.
float mistTo(vec3 eye, vec3 way, float dist, vec2 pixel, int view, out vec3 light) {
    light = vec3(0.0);
    if (frame.fog.x <= 0.0) return 0.0;
    vec4 f = textureLod(sampler2DArray(smokePicture, smokeEdge), vec3(pixel * frame.fog.zw, float(view + 6)), 0.0);
    light = f.rgb;
    return 1.0 - exp(-f.a * mistBetween(eye.y, way, dist));
}

#ifndef SMOKE_PROGRAM
// How much of the view smoke hides at this distance, and the light it sends from there to the eye.
float smokeTo(float dist, vec2 pixel, out vec3 light) {
    light = vec3(0.0);
    if (frame.volume.x < 0.5) return 0.0;
    vec3 at = vec3(pixel * frame.volume.zw, float(gl_ViewIndex));
    vec4 a = textureLod(sampler2DArray(smokePicture, smokeEdge), at, 0.0);
    if (a.a < 0.003) return 0.0;
    vec4 b = textureLod(sampler2DArray(smokePicture, smokeEdge), at + vec3(0.0, 0.0, 2.0), 0.0);
    float rest = max(a.a - b.x, 0.0), wide = 1.0 / max(b.w / a.a * 3.46, 0.04);
    float hidden = b.x * clamp((dist - b.y / max(b.x, 1e-4)) * wide + 0.5, 0.0, 1.0) + (rest > 1e-4 ? rest * clamp((dist - b.z / rest) * wide + 0.5, 0.0, 1.0) : 0.0);
    light = a.rgb * (hidden / a.a);
    return hidden;
}
// Everything that is between the eye and a place in the world.
vec3 seenThrough(vec3 c, vec3 way, float dist, vec2 pixel) {
    vec3 light;
    float mist = mistTo(frame.eye[gl_ViewIndex].xyz, way, dist, pixel, gl_ViewIndex, light);
    c = mix(c, light, mist);
    float hidden = smokeTo(dist, pixel, light);
    return c * (1.0 - hidden) + light;
}
// The share of it that is left.
float clearTo(vec3 way, float dist, vec2 pixel) {
    vec3 unused;
    return (1.0 - mistTo(frame.eye[gl_ViewIndex].xyz, way, dist, pixel, gl_ViewIndex, unused)) * (1.0 - smokeTo(dist, pixel, unused));
}
#endif
