#version 460
#extension GL_GOOGLE_include_directive : require
// Roads and their embankments: asphalt on the level roadbed, packed earth or grass on the banks, lit like the rest of the
// land. Lane markings are worked out per pixel from the (s, w) vertex attributes, with no extra geometry: solid edge
// lines, dashed centreline and crosswalk bars at each junction approach. Junction pads carry their per-node marking rule
// (turn guide arcs, stop bars and a hatched box) in the ROADG pad record, drawn here per pixel as well.
#define LAND(p)
#include "shade.glsl"
layout(location = 0) in vec3 vP;
layout(location = 1) in vec3 vN;
layout(location = 2) in float vKind;
layout(location = 3) in vec4 vRoad;
layout(location = 0) out vec4 o;

void main() {
  px = max(length(dFdx(vP)), length(dFdy(vP))) * pc.g.jit.z;
  vec3 V = normalize(pc.g.cam - vP), N = normalize(vN);
  if (dot(N, V) < 0.0) N = -N;
  float grain = n3(vP * 2.7), fine = n3(vP * 23.0);
  vec3 alb = vKind < 0.5 ? mix(vec3(0.082, 0.084, 0.088), vec3(0.125, 0.127, 0.130), 0.7 * grain + 0.3 * fine)
                         : mix(vec3(0.230, 0.190, 0.130), vec3(0.170, 0.240, 0.105), 0.55 * grain + 0.45 * fine);
  if (vKind < 0.5 && vRoad.w >= 0.0) {
    const float s = vRoad.x, w = vRoad.y, W = vRoad.z, edgeDist = vRoad.w;
    const float aw = abs(w);
    // crosswalk bars near either end of a segment, hidden outside the junction approach
    const float zone = 1.0 - smoothstep(2.2, 2.4, edgeDist);
    const float bars = step(0.35, edgeDist) * zone * step(fract((w + W) / 0.9), 0.5);
    // solid edge lines, faded out through the crosswalk
    const float edge = (1.0 - zone) * (1.0 - smoothstep(0.055, 0.075, abs(aw - (W - 0.22))));
    // dashed centreline, 3.5 m paint and 3.5 m gap
    const float centre = (1.0 - zone) * step(fract(s / 7.0), 0.5) * (1.0 - smoothstep(0.055, 0.075, aw));
    const float wear = 0.82 + 0.18 * grain;
    alb = mix(alb, vec3(0.70, 0.70, 0.67) * wear, bars);
    alb = mix(alb, vec3(0.78, 0.78, 0.74) * wear, edge);
    alb = mix(alb, vec3(0.80, 0.66, 0.20) * wear, centre);
  } else if (vKind < 0.5 && vRoad.w < -1.5) {
    // junction pad: vRoad = (local pad x, local pad z, pad header record index, -2). The pad record holds the node's
    // marking rule; arm records follow the polygon vertices. Everything is drawn procedurally here.
    const int hdr = int(vRoad.z + 0.5);
    const vec4 h0 = pc.g.ROADG.d[2 + 2 * hdr];
    const vec4 h1 = pc.g.ROADG.d[3 + 2 * hdr];
    const int polyN = int(h0.z + 0.5);
    const int packed = int(h0.w + 0.5);
    const int marks = packed & 255;
    const int armN = (packed >> 8) & 255;
    const float laneW = h1.y;
    const vec2 q = vRoad.xy;
    float white = 0.0, yellow = 0.0;
    // arm records: (outward dir x, z, half width, -3), (distance to pad edge, 0, 0, -3)
    const int arm0 = hdr + 1 + polyN;
    for (int a = 0; a < armN; a++) {
      const vec4 A = pc.g.ROADG.d[2 + 2 * (arm0 + a)];
      const vec4 B = pc.g.ROADG.d[3 + 2 * (arm0 + a)];
      const vec2 dir = normalize(A.xy);
      const vec2 side = vec2(-dir.y, dir.x);
      const float u = dot(q, dir), t = dot(q, side);
      if ((marks & 2) != 0) {
        // stop bar across the arm near where the pad ends
        const float su = max(B.x - 0.9, 0.0);
        const float bar = 1.0 - smoothstep(0.10, 0.17, abs(u - su));
        const float span = 1.0 - smoothstep(A.z - 0.15, A.z - 0.02, abs(t));
        white = max(white, bar * span);
      }
      if ((marks & 1) != 0) {
        // turn guide arcs between this arm and every later arm: lanes +-laneW connect across the pad
        for (int b = a + 1; b < armN; b++) {
          const vec4 C = pc.g.ROADG.d[2 + 2 * (arm0 + b)];
          const vec4 D = pc.g.ROADG.d[3 + 2 * (arm0 + b)];
          const vec2 dirB = normalize(C.xy), sideB = vec2(-dirB.y, dirB.x);
          for (int sgn = -1; sgn <= 1; sgn += 2) {
            const float sg = float(sgn);
            const vec2 P0 = dir * (B.x * 0.55) + side * (laneW * sg);
            const vec2 P2 = dirB * (D.x * 0.55) - sideB * (laneW * sg);
            float best = 1e9;
            vec2 prev = P0;
            for (int k = 1; k <= 12; k++) {
              const float tt = float(k) / 12.0, uu = 1.0 - tt;
              const vec2 pt = uu * uu * P0 + 2.0 * uu * tt * vec2(0.0) + tt * tt * P2;
              const vec2 e = pt - prev;
              const float l2 = max(dot(e, e), 1e-9);
              const float h = clamp(dot(q - prev, e) / l2, 0.0, 1.0);
              best = min(best, distance(q, prev + e * h));
              prev = pt;
            }
            yellow = max(yellow, 0.85 * (1.0 - smoothstep(0.07, 0.13, best)));
          }
        }
      }
    }
    if ((marks & 4) != 0) {
      // hatched box in the middle of the junction
      const float box = max(laneW * 1.15, 1.0), boxD = max(abs(q.x), abs(q.y));
      const float border = 1.0 - smoothstep(0.10, 0.16, abs(boxD - box));
      const float inner = 1.0 - smoothstep(box - 0.22, box - 0.14, boxD);
      const float stripes = step(fract((q.x + q.y) / 0.85), 0.30);
      yellow = max(yellow, max(border, 0.9 * inner * stripes));
    }
    const float wear = 0.82 + 0.18 * grain;
    alb = mix(alb, vec3(0.78, 0.78, 0.74) * wear, clamp(white, 0.0, 1.0));
    alb = mix(alb, vec3(0.80, 0.66, 0.20) * wear, clamp(yellow, 0.0, 1.0));
  }
  float sun = max(dot(N, pc.g.sun), 0.0);
  if (sun > 0.0) sun *= sunVisible(vP.xz, vP.y, -1);
  packLit(N, sun);
  cloudy = cloudLight(vP);
  o = vec4(finish(alb / PI * (sunlight() * sun + ambient() * (0.6 + 0.4 * N.y)), vP), 1.0);
}
