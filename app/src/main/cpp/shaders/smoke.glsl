// What the smoke shaders share. Mirrors render/smoke.h and the buffer that render/smoke_renderer.cpp fills.
struct Parcel { vec3 at; float radius; vec4 turn; vec3 noise; float grain; float thick, heat, ragged, tint; };
struct Volume {
    vec4 corner;       // w: size of a cell
    ivec4 size;        // w: its first parcel
    ivec4 place;       // where it starts in the big grid; w: how many parcels it has
    vec4 lo, hi;       // the space it answers for; w: how strongly it lights up against the sun; how far it has faded in
    vec4 color0;       // w: the thickness a full cell stands for
    vec4 color1;       // w: crisp
    vec4 fire;
    vec4 middle;       // moves along with it; w: how many of its finest lumps to a metre
    vec4 tall;         // how much higher than wide its parcels are; no edge is sharper than this, in metres
    vec4 bend;         // how often to a metre the balls are bent out of shape, by how many metres; its age; how large the whole cloud is
};
const int MOST_VOLUMES = 12;
layout(std430, set = 0, binding = 19) readonly buffer Smoke {
    ivec4 counts;      // volumes, steps along each line of sight, full pixels to one of the small picture, which eye a check looks at
    vec4 view;         // size of the picture that is being drawn, in pixels, and how many of the small one that is
    vec4 shadeMiddle;  // what the sun's view of the smoke covers: its middle, and half its width and height as directions
    vec4 shadeAcross;
    vec4 shadeDown;
    Volume volumes[MOST_VOLUMES];
    Parcel parcels[];
} smoke;

layout(set = 0, binding = 20) uniform sampler edge;      // stops at the edge
layout(set = 0, binding = 21) uniform texture3D lumps;   // tools/textures/noise.py
layout(set = 0, binding = 22) uniform texture3D grid;    // thickness, heat, share of the second colour
layout(set = 0, binding = 23) uniform texture3D gridLight;  // light from all round; a: how much sun gets here
const vec3 GRID = vec3(128.0, 128.0, 160.0);

vec3 turned(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }

// A place in the world as a place in the big grid, kept half a cell inside its own part.
vec3 inGrid(Volume v, vec3 p) { return (clamp((p - v.corner.xyz) / v.corner.w, vec3(0.5), vec3(v.size.xyz) - 0.5) + vec3(v.place.xyz)) / GRID; }
bool within(Volume v, vec3 p) { return all(greaterThanEqual(p, v.lo.xyz)) && all(lessThan(p, v.hi.xyz)); }

// Where a line enters and leaves it.
vec2 crossing(Volume v, vec3 from, vec3 way) {
    vec3 k = 1.0 / (way + vec3(1e-6) * (step(vec3(0.0), way) * 2.0 - 1.0)), a = (v.lo.xyz - from) * k, b = (v.hi.xyz - from) * k, lo = min(a, b), hi = max(a, b);
    return vec2(max(max(lo.x, lo.y), max(lo.z, 0.0)), min(hi.x, min(hi.y, hi.z)));
}
