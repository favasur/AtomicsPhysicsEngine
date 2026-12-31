// The working things of the camp (enum Build, 170 to 179; survival_curios.inc): a rain catcher, a trail cairn, a tripod
// over the fire, a wind harp, a pendulum that writes down shocks, a sundial, a weather glass, a needle of
// lodestone, a snare and a grindstone. Each stands on y = 0 with its front to +z. pose carries what the thing does, so that it is seen to do it. Include after work.glsl.
bool curioBounds(int kind, inout vec3 low, inout vec3 high) {
  if (kind < BK_RAINCATCH || kind > BK_GRINDSTONE) return false;
  low = vec3(-0.45, 0.0, -0.45);
  high = vec3(0.45, 1.10, 0.45);
  if (kind == BK_CAIRN) low = vec3(-0.50, 0.0, -0.50), high = vec3(0.50, 1.34, 0.50);
  else if (kind == BK_TRIPOD) low = vec3(-0.60, 0.0, -0.60), high = vec3(0.60, 1.38, 0.60);
  else if (kind == BK_HARP) low = vec3(-0.86, 0.0, -0.30), high = vec3(0.86, 1.70, 0.30);
  else if (kind == BK_SEISMO) low = vec3(-0.58, 0.0, -0.36), high = vec3(0.58, 1.34, 0.36);
  else if (kind == BK_SUNDIAL) low = vec3(-0.55, 0.0, -0.36), high = vec3(0.55, 1.32, 0.36);
  else if (kind == BK_GLASSJAR) low = vec3(-0.24, 0.0, -0.20), high = vec3(0.27, 1.40, 0.20);
  else if (kind == BK_LODESTONE) low = vec3(-0.34, 0.0, -0.34), high = vec3(0.34, 0.90, 0.34);
  else if (kind == BK_SNARE) low = vec3(-0.50, 0.0, -0.30), high = vec3(0.50, 1.50, 0.30);  // sprung, it stands upright
  else if (kind == BK_GRINDSTONE) low = vec3(-0.46, 0.0, -0.36), high = vec3(0.46, 0.98, 0.36);
  return true;
}

#ifndef GEAR_BOXES
const int MT_CUWATER = 90, MT_CUGLASS = 91, MT_CUMEAT = 92, MT_CURED = 93, MT_CUDIAL = 94, MT_CUGUT = 95, MT_CUNEEDLE = 96;

// a ring of thickness r, radius R, round the y axis
float curioRing(vec3 q, float R, float r) { return length(vec2(length(q.xz) - R, q.y)) - r; }

// pose: how full it is, 0 to 1, and 2 more while rain runs into it
void rainCatch(vec3 p, float seed, float pose) {
  bool raining = pose > 1.5;
  float fill = clamp(pose - (raining ? 2.0 : 0.0), 0.0, 1.0);
  // three sticks hold a ring, and the ring holds a funnel of canvas
  for (int k = 0; k < 3; k++) {
    vec2 v = around(1.333 * float(k) + 0.7);
    vec3 top = vec3(0.34 * v.x, 0.99, 0.34 * v.y), foot = vec3(0.39 * v.x, 0.0, 0.39 * v.y);
    pole(p, foot, top + vec3(0.02 * v.x, 0.07, 0.02 * v.y), 0.019, MT_BARK, seed + float(k));
    lash(p, top, vec3(0.0, 1.0, 0.0), 0.032, 0.022);
  }
  put(curioRing(p - vec3(0.0, 0.99, 0.0), 0.34, 0.016), MT_SPLIT, vec3(1.0, 0.0, 0.0), 0.0, 0.4);
  float v = clamp((p.y - 0.66) / 0.33, 0.0, 1.0), pleat = 0.008 * sin(diamond(p.xz) * 18.85) * v;
  float skin = max((abs(length(p.xz) - mix(0.045, 0.335, v) - pleat) - 0.005) * 0.68, max(0.66 - p.y, p.y - 0.99));
  put(skin, MT_CANVAS, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  put(curioRing(p - vec3(0.0, 0.655, 0.0), 0.047, 0.010), MT_ROPE, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  // a coopered bucket under the spout: staves, two hoops of iron, open above
  float rr = length(p.xz), R = 0.165 + 0.05 * p.y;
  float groove = 0.004 * smoothstep(0.42, 0.5, abs(fract(diamond(p.xz) * 4.0) - 0.5));
  float staves = max(abs(rr - R + groove) - 0.013, p.y - 0.36);
  put(max(staves, -p.y) * 0.95, p.y > 0.352 ? MT_END : MT_PLANK, vec3(0.0, 1.0, 0.0), rr, floor(diamond(p.xz) * 4.0) * 0.13);
  put(max(rr - R, abs(p.y - 0.015) - 0.012), MT_PLANK, vec3(1.0, 0.0, 0.0), 0.0, 0.7);
  for (int k = 0; k < 2; k++) {
    float y = k == 0 ? 0.07 : 0.29;
    put(max(abs(rr - 0.165 - 0.05 * y - 0.015) - 0.004, abs(p.y - y) - 0.014), MT_IRON, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  }
  float level = 0.03 + 0.315 * fill;
  if (fill > 0.01)
    put(max(rr - R + 0.01, abs(p.y - level + 0.008) - 0.008), MT_CUWATER, vec3(0.0, 1.0, 0.0), rr, raining ? 1.0 : 0.0);
  // a float on a stick: its red knot stands higher the more there is
  vec3 f = p - vec3(0.10, level, 0.075);
  put(rodTo(f, vec3(0.0, 0.0, 0.0), vec3(0.0, 0.30, 0.0), max(0.006, 0.5 * px)), MT_SPLIT, vec3(0.0, 1.0, 0.0), 0.0, 0.2);
  put(length(f - vec3(0.0, 0.305, 0.0)) - 0.022, MT_CURED, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  if (raining && px < 0.012) {  // drops falling from the spout
    float y = p.y + pc.g.time * 1.3, cell = floor(y / 0.11);
    vec3 d = vec3(p.x, (y - (cell + 0.5) * 0.11) * 0.6, p.z);
    put(max((length(d) - max(0.007, 0.7 * px)) * 0.8, max(p.y - 0.65, level - p.y)), MT_CUWATER, vec3(0.0, 1.0, 0.0), 0.3, 1.0);
  }
}

// pose: which way the board points, radians from the front of the cairn
void trailCairn(vec3 p, float seed, float pose) {
  float y = 0.0;
  for (int k = 0; k < 6; k++) {
    vec3 r = gearRand(seed, 620 + k);
    float wide = 0.31 - 0.040 * float(k), high_ = 0.075 - 0.004 * float(k) + 0.018 * r.z;
    vec3 q = p - vec3(0.05 * (r.x - 0.5), y + high_ * 0.9, 0.05 * (r.y - 0.5));
    y += high_ * 1.72;
    float box = length(max(abs(q) - vec3(wide, high_, wide), 0.0));
    if (box > min(gearNear, 0.05)) {
      put(box, MT_STONE, vec3(1.0, 0.0, 0.0), 0.0, r.x);
      continue;
    }
    q.xz = turned(q.xz, 6.0 * r.z);
    float d = cobble(q, vec3(wide, high_, wide * (0.72 + 0.2 * r.y)), r) + knapped(p + seed, 9.0) +
              0.006 * (n3(p * 41.0) - 0.5);
    put(d * 0.85, MT_STONE, vec3(1.0, 0.0, 0.0), 0.0, r.x + 2.0 * r.y);
  }
  pole(p, vec3(0.0, y - 0.10, 0.0), vec3(0.0, 1.28, 0.0), 0.030, MT_BARK, seed);
  // the board: a plank cut to a point, turned the way it shows, two notches and a red mark
  vec3 q = p - vec3(0.0, 1.17, 0.0);
  q.xz = vec2(q.x * sin(pose) + q.z * cos(pose), q.x * cos(pose) - q.z * sin(pose));  // x: along it
  float tip = max(abs(q.y) + 0.62 * (q.x - 0.34), q.x - 0.44) * 0.8;
  float board = max(max(tip, -q.x - 0.14), max(abs(q.y) - 0.072, abs(q.z) - 0.016));
  if (board < 0.02) board += 0.003 * (n3(p * 40.0 + seed) - 0.5);
  float cut = max(abs(abs(q.x - 0.07) - 0.035) - 0.008, abs(abs(q.z) - 0.016) - 0.004);
  board = max(board, -max(cut, abs(q.y) - 0.045));
  put(board * 0.9, q.x > 0.25 ? MT_CURED : MT_PLANK, vec3(sin(pose), 0.0, cos(pose)), 0.0, 0.3);
  lash(p, vec3(0.0, 1.17, 0.0), vec3(0.0, 1.0, 0.0), 0.040, 0.050);
  put(length(p - vec3(0.0, 1.29, 0.0)) - 0.034, MT_CURED, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
}

// pose: pieces of meat hung raw, and 10 times the pieces that are done
void tripod(vec3 p, float seed, float pose) {
  int done = int(pose / 10.0 + 0.01), raw = int(pose - 10.0 * float(done) + 0.01);
  for (int k = 0; k < 3; k++) {
    vec2 v = around(1.333 * float(k) + 0.45);
    pole(p, vec3(0.56 * v.x, 0.0, 0.56 * v.y), vec3(-0.09 * v.x, 1.34, -0.09 * v.y), 0.024, MT_BARK, seed + float(k));
  }
  lash(p, vec3(0.0, 1.165, 0.0), vec3(0.0, 1.0, 0.0), 0.060, 0.050);
  // a rope down to a green stick that lies across, where the meat hangs
  put(rodTo(p, vec3(0.0, 1.13, 0.0), vec3(0.0, 0.83, 0.0), max(0.008, 0.6 * px)), MT_ROPE, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  pole(p, vec3(-0.27, 0.83, 0.0), vec3(0.27, 0.83, 0.0), 0.014, MT_SPLIT, seed + 7.0);
  int n = min(raw + done, 3);
  for (int k = 0; k < n; k++) {
    float x = n == 1 ? 0.10 : n == 2 ? -0.11 + 0.22 * float(k) : -0.17 + 0.17 * float(k);
    vec3 r = gearRand(seed, 640 + k), q = p - vec3(x, 0.69 + 0.015 * r.x, 0.0);
    put(rodTo(q, vec3(0.0, 0.06, 0.0), vec3(0.0, 0.14, 0.0), 0.004), MT_IRON, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
    q.xz = turned(q.xz, 3.0 * r.y);
    float d = (length(q / vec3(0.052, 0.094, 0.036)) - 1.0) * 0.036 + 0.014 * (n3(p * 31.0 + seed) - 0.5);
    put(d * 0.8, MT_CUMEAT, vec3(0.0, 1.0, 0.0), 0.0, k < done ? 1.0 : 0.0);
  }
}

// pose: the string that sounds (0 to 5) and, after the point, how hard the wind drives it
void windHarp(vec3 p, float seed, float pose) {
  int sung = int(pose);
  float amp = fract(pose);
  vec3 m = vec3(abs(p.x), p.y, p.z);
  float s = step(0.0, p.x);
  pole(m, vec3(0.50, 0.0, 0.0), vec3(0.43, 1.62, 0.0), 0.036, MT_SPLIT, seed + s);
  pole(m, vec3(0.49, 0.10, 0.0), vec3(0.52, 0.0, 0.26), 0.022, MT_BARK, seed + 2.0 + s);
  pole(m, vec3(0.49, 0.10, 0.0), vec3(0.52, 0.0, -0.26), 0.022, MT_BARK, seed + 4.0 + s);
  // the box that gives the strings their voice, with a round hole in its face
  vec3 b = p - vec3(0.0, 0.36, 0.0);
  float box = max(boxTo(b, vec3(0.47, 0.105, 0.085), 0.02), 0.052 - length(b.xy));
  if (box < 0.02) box += 0.0025 * (n3(p * vec3(6.0, 60.0, 60.0) + seed) - 0.5);
  put(box * 0.9, abs(b.x) > 0.455 ? MT_END : MT_PLANK, vec3(1.0, 0.0, 0.0), length(b.yz), 0.55);
  put(max(curioRing(b.xzy - vec3(0.0, 0.085, 0.0), 0.062, 0.007), -p.z), MT_CURED, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  pole(p, vec3(-0.50, 1.30, 0.0), vec3(0.50, 1.62, 0.0), 0.028, MT_SPLIT, seed + 8.0);
  lash(m, vec3(0.44, p.x < 0.0 ? 1.34 : 1.58, 0.0), vec3(0.0, 1.0, 0.0), 0.046, 0.04);
  // six strings; they stand still in calm air and are a blur in a blow
  float i = clamp(floor((p.x + 0.30) / 0.12 + 0.5), 0.0, 5.0), x = -0.30 + 0.12 * i;
  float top = 1.46 + 0.32 * x, at = clamp((p.y - 0.46) / (top - 0.46), 0.0, 1.0);
  float much = amp * (int(i) == sung ? 0.028 : 0.007);
  float swing = much * sin(PI * at) * sin(pc.g.time * (37.0 + 6.0 * i) + i);
  float thick = max(0.0028, 0.55 * px);
  float d = max(length(vec2(p.x - x, p.z - swing)) - thick, max(0.46 - p.y, p.y - top));
  put(d * 0.7, MT_CUGUT, vec3(0.0, 1.0, 0.0), int(i) == sung && amp > 0.02 ? 1.0 : 0.0, i);
  put(length(p - vec3(x, 0.47, 0.0)) - 0.012, MT_END, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  put(rodTo(p, vec3(x, top, -0.04), vec3(x, top, 0.035), 0.008), MT_END, vec3(0.0, 0.0, 1.0), 0.0, 0.0);
  // a strip of cloth at the high end tells the wind: it hangs in calm and stands out in a blow
  vec3 q = p - vec3(0.50, 1.62, 0.0);
  float lift = clamp(amp * 1.6, 0.0, 1.0);
  vec2 dir = normalize(vec2(0.15 + lift, -1.0 + 0.95 * lift));
  float along = dot(q.xy, dir), off = dot(q.xy, vec2(-dir.y, dir.x)) - 0.03 * amp * sin(along * 28.0 - pc.g.time * 11.0);
  float flag = max(max(abs(q.z) - 0.004, abs(off) - 0.028 * (1.0 - 1.8 * along)), max(-along, along - 0.34));
  put(flag * 0.6, MT_CURED, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
}

// pose: 64 x the way it swings (0 to 63 round) + 2 x the trace left in the tray (0 to 31) + the angle of the pendulum + 1
void seismograph(vec3 p, float seed, float pose) {
  float way = floor(pose / 64.0), rest = pose - 64.0 * way, peak = floor(rest / 2.0), angle = rest - 2.0 * peak - 1.0;
  float az = way * PI / 32.0;
  vec3 m = vec3(abs(p.x), p.y, abs(p.z));
  float s = step(0.0, p.x) + 2.0 * step(0.0, p.z);
  // two pairs of legs and the beam between them
  pole(m, vec3(0.54, 0.0, 0.30), vec3(0.42, 1.30, 0.0), 0.028, MT_BARK, seed + s);
  pole(p, vec3(-0.50, 1.24, 0.0), vec3(0.50, 1.24, 0.0), 0.032, MT_SPLIT, seed + 5.0);
  lash(m, vec3(0.43, 1.24, 0.0), vec3(1.0, 0.0, 0.0), 0.052, 0.035);
  // the tray of smoked clay, on a flat stone
  vec3 t = p - vec3(0.0, 0.16, 0.0);
  float tray = max(length(t.xz) - 0.34, abs(t.y) - 0.035);
  tray = max(tray, -max(length(t.xz) - 0.31, -t.y + 0.012));
  put(tray, MT_PLANK, vec3(1.0, 0.0, 0.0), length(t.xz), 0.2);
  // the trace: a line as long as the strongest shock, in the way it came, scratched through the soot
  vec2 u = vec2(t.x * sin(az) + t.z * cos(az), t.x * cos(az) - t.z * sin(az));
  float reach = 0.012 + 0.27 * peak / 31.0;
  float line = max(abs(u.y - 0.004 * sin(u.x * 90.0 + seed)) - 0.005, abs(u.x) - reach);
  put(max(length(t.xz) - 0.31, abs(t.y - 0.008) - 0.006), line < 0.0 ? MT_CUDIAL : MT_COAL, vec3(1.0, 0.0, 0.0), 0.0, 3.0);
  put(max(boxTo(p - vec3(0.0, 0.06, 0.0), vec3(0.28, 0.062, 0.24), 0.03), -p.y) + knapped(p, 9.0), MT_STONE,
      vec3(1.0, 0.0, 0.0), 0.0, 1.4);
  // the pendulum: rope from the beam, a heavy stone ball in an iron band, a bone point that just touches
  vec3 pivot = vec3(0.0, 1.21, 0.0), down = vec3(sin(angle) * sin(az), -cos(angle), sin(angle) * cos(az));
  vec3 bob = pivot + down * 0.80;
  put(rodTo(p, pivot, bob, max(0.007, 0.6 * px)), MT_ROPE, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  lash(p, pivot + vec3(0.0, 0.03, 0.0), vec3(1.0, 0.0, 0.0), 0.040, 0.020);
  vec3 q = p - bob;
  put(length(q) - 0.105 + 0.008 * (n3(q * 26.0 + seed) - 0.5), MT_STONE, vec3(1.0, 0.0, 0.0), 0.0, 0.9);
  put(max(length(q) - 0.112, abs(dot(q, down)) - 0.018), MT_IRON, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  put(rodTo(p, bob + down * 0.10, bob + down * 0.228, max(0.006, 0.5 * px)), MT_IRON, down, 0.0, 0.0);
}

// pose: how high the axis of the sky stands where you are (radians). The thing is turned so that +z looks along it
void sunDial(vec3 p, float seed, float pose) {
  // a column of dressed stone on a step
  put(boxTo(p - vec3(0.0, 0.05, 0.0), vec3(0.28, 0.05, 0.28), 0.015) + knapped(p + seed, 13.0), MT_STONE,
      vec3(1.0, 0.0, 0.0), 0.0, 1.1);
  float waist = 0.135 - 0.02 * sin(clamp((p.y - 0.1) / 0.66, 0.0, 1.0) * PI);
  vec3 c = vec3(p.x, p.y - 0.46, p.z);
  put(boxTo(c, vec3(waist, 0.38, waist), 0.035) * 0.85 + 0.008 * (n3(p * 31.0) - 0.5), MT_STONE, vec3(0.0, 1.0, 0.0), 0.0, 0.35);
  // the plate lies along the axis: a is that way, w straight off its face
  float se = sin(pose), ce = cos(pose);
  vec3 a = vec3(0.0, se, ce), m = vec3(0.0, ce, -se), q = p - vec3(0.0, 0.98, 0.0);
  vec3 u = vec3(q.x, dot(q, a), dot(q, m));  // across, along, off
  put(boxTo(u + vec3(0.0, 0.0, 0.035), vec3(0.52, 0.23, 0.035), 0.012), MT_CUDIAL, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  put(length(max(vec2(length(p.xz) - 0.09, abs(p.y - 0.88) - 0.06), 0.0)) - 0.005, MT_STONE, vec3(0.0, 1.0, 0.0), 0.0, 0.6);
  // the fin, 12 cm high: its shadow lies 0.12 x tan(hour from noon) aside
  float fin = boxTo(u - vec3(0.0, 0.0, 0.060), vec3(0.0045, 0.19, 0.060), 0.001);
  put(fin, MT_IRON, a, 0.0, 0.0);
  put(boxTo(u - vec3(0.0, 0.0, 0.122), vec3(0.008, 0.19, 0.004), 0.002), MT_CURED, a, 0.0, 0.0);
}

// pose: how high the water stands in the spout, 0 to 1
void weatherGlass(vec3 p, float seed, float pose) {
  pole(p, vec3(0.0, 0.0, 0.0), vec3(0.0, 0.95, 0.0), 0.040, MT_BARK, seed);
  vec3 m = vec3(abs(p.x), p.y, abs(p.z));
  pole(m, vec3(0.20, 0.0, 0.14), vec3(0.02, 0.42, 0.02), 0.018, MT_BARK, seed + 1.0);
  beam(p, vec3(0.05, 0.955, 0.0), vec3(0.19, 0.018, 0.13), vec3(1.0, 0.0, 0.0), MT_PLANK, seed + 2.0);
  // the flask, half full
  vec3 q = p - vec3(-0.03, 1.10, 0.0);
  put(length(q * vec3(1.0, 1.06, 1.0)) - 0.128, MT_CUGLASS, vec3(0.0, 1.0, 0.0), q.y < -0.02 ? 1.0 : 0.0, 0.0);
  put(curioRing(p - vec3(-0.03, 0.985, 0.0), 0.075, 0.016), MT_ROPE, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  put(max(length(vec2(q.x, q.z)) - 0.034, abs(q.y - 0.135) - 0.026), MT_END, vec3(0.0, 1.0, 0.0), length(q.xz), 0.3);
  // the spout, open to the air: the water in it rises when the air grows light
  float level = 1.02 + 0.30 * clamp(pose, 0.0, 1.0);
  vec3 low_ = vec3(0.05, 1.02, 0.03), bend = vec3(0.17, 1.03, 0.05), high_ = vec3(0.19, 1.36, 0.05);
  float spout = min(rodTo(p, low_, bend, 0.022), rodTo(p, bend, high_, 0.022));
  put(spout, MT_CUGLASS, vec3(0.0, 1.0, 0.0), p.y < level ? 1.0 : 0.0, 1.0);
  put(curioRing(p - vec3(0.19, level, 0.05), 0.024, 0.006), MT_CURED, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  // a notched stick to read it by
  beam(p, vec3(0.235, 1.15, 0.02), vec3(0.016, 0.18, 0.012), vec3(0.0, 1.0, 0.0), MT_SPLIT, seed + 3.0);
  float notch = (fract((p.y - 1.02) / 0.05) - 0.5) * 0.05;
  put(max(boxTo(p - vec3(0.235, 1.17, 0.034), vec3(0.016, 0.15, 0.003), 0.001), abs(notch) - 0.004), MT_COAL,
      vec3(1.0, 0.0, 0.0), 0.0, 3.0);
}

// pose: which way the needle lies, radians from the front
void lodestone(vec3 p, float seed, float pose) {
  float taper = 0.155 - 0.05 * clamp(p.y / 0.74, 0.0, 1.0);
  put(boxTo(p - vec3(0.0, 0.37, 0.0), vec3(taper, 0.37, taper), 0.03) * 0.85 + knapped(p + seed, 12.0), MT_STONE,
      vec3(0.0, 1.0, 0.0), 0.0, 0.2);
  // a wide bowl of fired clay with water in it
  vec3 q = p - vec3(0.0, 0.78, 0.0);
  float rr = length(q.xz);
  float bowl = max(max(length(vec2(rr, q.y * 2.6 - 0.16)) - 0.30, -(length(vec2(rr, q.y * 2.6 - 0.19)) - 0.268)), q.y - 0.065);
  put(bowl * 0.38, MT_CLAY, vec3(0.0, 1.0, 0.0), 0.0, 0.6);
  put(max(rr - 0.265, abs(q.y - 0.030) - 0.006), MT_CUWATER, vec3(0.0, 1.0, 0.0), rr, 0.0);
  // on a disc of wood floats the needle: its red end finds the hollows
  put(max(rr - 0.085, abs(q.y - 0.046) - 0.010), MT_END, vec3(0.0, 1.0, 0.0), rr, 0.8);
  vec2 v = vec2(q.x * sin(pose) + q.z * cos(pose), q.x * cos(pose) - q.z * sin(pose));
  float needle = max(abs(v.y) + 0.10 * abs(v.x) - 0.024, max(abs(v.x) - 0.235, abs(q.y - 0.065) - 0.007));
  put(needle * 0.9, v.x > 0.02 ? MT_CURED : MT_CUNEEDLE, vec3(sin(pose), 0.0, cos(pose)), 0.0, 0.0);
  put(length(q - vec3(0.0, 0.075, 0.0)) - 0.014, MT_CUNEEDLE, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  // four notches in the rim, and a lump of the black stone beside it
  vec3 n = vec3(abs(q.x), q.y - 0.068, abs(q.z));
  put(min(boxTo(n - vec3(0.29, 0.0, 0.0), vec3(0.022, 0.006, 0.008), 0.002),
          boxTo(n - vec3(0.0, 0.0, 0.29), vec3(0.008, 0.006, 0.022), 0.002)), MT_IRON, vec3(1.0, 0.0, 0.0), 0.0, 0.0);
  vec3 r = gearRand(seed, 660), c = p - vec3(0.21, 0.06, 0.19);
  put(cobble(c, vec3(0.085, 0.065, 0.075), r) + 0.02 * (n3(p * 34.0) - 0.5), MT_COAL, vec3(1.0, 0.0, 0.0), 0.0, 3.0);
}

// pose: 0 it is set, its sapling bent; 1 it has sprung
void snare(vec3 p, float seed, float pose) {
  bool sprung = pose > 0.5;
  // the sapling, in four straight pieces: bent down to the trigger, or upright again
  vec3 a = vec3(-0.28, 0.0, 0.0);
  for (int k = 0; k < 4; k++) {
    float w = sprung ? 0.09 * float(k + 1) : 1.05 * float(k) - 0.55;  // bent: it leans back, then over to the trigger
    vec3 b = a + 0.36 * vec3(sin(w), cos(w), 0.0);
    pole(p, a, b, 0.017 - 0.003 * float(k), MT_BARK, seed + float(k));
    a = b;
  }
  // two pegs with a cross piece hold the cord
  pole(p, vec3(0.16, 0.0, -0.13), vec3(0.16, 0.24, -0.13), 0.014, MT_SPLIT, seed + 5.0);
  pole(p, vec3(0.16, 0.0, 0.13), vec3(0.16, 0.24, 0.13), 0.014, MT_SPLIT, seed + 6.0);
  if (!sprung) pole(p, vec3(0.16, 0.20, -0.17), vec3(0.16, 0.20, 0.17), 0.011, MT_SPLIT, seed + 7.0);
  vec3 low_ = sprung ? a - vec3(0.0, 0.55, 0.0) : vec3(0.16, 0.20, 0.0);
  put(rodTo(p, a, low_, max(0.005, 0.5 * px)), MT_ROPE, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  // the noose stands across the run
  vec3 q = p - low_ + vec3(0.0, 0.085, 0.0);
  put(length(vec2(length(q.zy) - 0.080, q.x)) - max(0.0045, 0.5 * px), MT_ROPE, vec3(0.0, 0.0, 1.0), 0.0, 0.0);
}

// pose: how far the wheel has turned, radians
void grindstone(vec3 p, float seed, float pose) {
  vec3 m = vec3(p.xy, abs(p.z));
  pole(m, vec3(-0.36, 0.0, 0.13), vec3(0.02, 0.62, 0.13), 0.026, MT_BARK, seed);
  pole(m, vec3(0.36, 0.0, 0.13), vec3(-0.02, 0.62, 0.13), 0.026, MT_BARK, seed + 1.0);
  lash(m, vec3(0.0, 0.585, 0.13), vec3(0.0, 1.0, 0.0), 0.046, 0.030);
  pole(m, vec3(-0.27, 0.16, 0.13), vec3(0.27, 0.16, 0.13), 0.018, MT_BARK, seed + 2.0);
  // the wheel, worn a little out of round, with a square eye
  vec3 q = p - vec3(0.0, 0.66, 0.0);
  float s = sin(pose), c = cos(pose);
  q.xy = vec2(c * q.x + s * q.y, c * q.y - s * q.x);
  float rr = length(q.xy);
  float wheel = max(rr - 0.25 - 0.004 * sin(3.0 * bearing(q.y, q.x)), abs(q.z) - 0.040);
  wheel = max(wheel, 0.030 - max(abs(q.x), abs(q.y))) + 0.004 * (n3(q * 42.0) - 0.5);
  put(wheel * 0.85, MT_STONE, vec3(0.0, 0.0, 1.0), rr, 0.6);
  put(boxTo(q, vec3(0.022, 0.022, 0.20), 0.004), MT_IRON, vec3(0.0, 0.0, 1.0), 0.0, 0.0);
  put(rodTo(q, vec3(0.0, 0.0, 0.20), vec3(0.0, 0.17, 0.20), 0.012), MT_IRON, vec3(0.0, 1.0, 0.0), 0.0, 0.0);
  pole(q, vec3(0.0, 0.17, 0.19), vec3(0.0, 0.17, 0.32), 0.017, MT_SPLIT, seed + 3.0);
  // a trough of water under it
  vec3 w = p - vec3(0.0, 0.36, 0.0);
  float trough = max(boxTo(w, vec3(0.25, 0.065, 0.075), 0.008), -boxTo(w - vec3(0.0, 0.03, 0.0), vec3(0.23, 0.065, 0.056), 0.004));
  put(trough, w.y > 0.055 ? MT_END : MT_PLANK, vec3(1.0, 0.0, 0.0), 0.0, 0.3);
  put(boxTo(w - vec3(0.0, 0.02, 0.0), vec3(0.23, 0.010, 0.056), 0.0), MT_CUWATER, vec3(0.0, 1.0, 0.0), length(w.xz), 0.0);
}

void curioDist(int kind, vec3 p, float seed, float pose) {
  if (kind == BK_RAINCATCH) rainCatch(p, seed, pose);
  else if (kind == BK_CAIRN) trailCairn(p, seed, pose);
  else if (kind == BK_TRIPOD) tripod(p, seed, pose);
  else if (kind == BK_HARP) windHarp(p, seed, pose);
  else if (kind == BK_SEISMO) seismograph(p, seed, pose);
  else if (kind == BK_SUNDIAL) sunDial(p, seed, pose);
  else if (kind == BK_GLASSJAR) weatherGlass(p, seed, pose);
  else if (kind == BK_SNARE) snare(p, seed, pose);
  else if (kind == BK_GRINDSTONE) grindstone(p, seed, pose);
  else lodestone(p, seed, pose);
}

// ---- what only these are made of
void curioLook(int made, vec3 p, vec3 w, float blot, float foot, float pose, inout GearLook g, out float freq, out float depth) {
  freq = 40.0;
  depth = 0.0006;
  if (made == MT_CUWATER) {
    g.alb = vec3(0.018, 0.055, 0.070) * (0.8 + 0.4 * blot);
    g.rough = 0.06;
    // the rings where drops strike
    if (buildId > 0.5) g.alb += vec3(0.05) * smoothstep(0.75, 0.95, sin(buildRing * 190.0 - pc.g.time * 14.0)) * clamp(2.0 - 60.0 * foot, 0.0, 1.0);
    depth = 0.0;
  } else if (made == MT_CUGLASS) {
    g.alb = buildRing > 0.5 ? vec3(0.015, 0.115, 0.160) : vec3(0.30, 0.38, 0.34) * (0.85 + 0.3 * blot);
    g.rough = 0.05;
    freq = 9.0;
    depth = 0.0016;
  } else if (made == MT_CUMEAT) {
    float fat = smoothstep(0.60, 0.70, n3(w * vec3(31.0, 9.0, 31.0)));
    g.alb = buildId > 0.5 ? mix(vec3(0.095, 0.035, 0.012), vec3(0.27, 0.115, 0.033), n3(w * 23.0))
                          : mix(vec3(0.30, 0.040, 0.035), vec3(0.50, 0.33, 0.27), fat);
    g.rough = buildId > 0.5 ? 0.45 : 0.30;
    depth = 0.0025;
  } else if (made == MT_CURED) {
    g.alb = vec3(0.36, 0.045, 0.020) * (0.65 + 0.7 * gearFine(w, 34.0, foot));
    g.rough = 0.8;
  } else if (made == MT_CUDIAL) {
    g.alb = vec3(0.36, 0.30, 0.20) * (0.78 + 0.3 * blot) * (0.88 + 0.24 * gearFine(w, 80.0, foot));
    g.rough = 0.85;
    depth = 0.0014;
    // the hour lines: shadows of the fin fall 0.12 x tan(h) aside of it; the noon line is red, three and nine are wide
    if (pose < 4.0 && abs(p.x) > 0.001) {
      float best = 1.0, hour = 0.0;
      for (int k = -5; k <= 5; k++) {
        float d = abs(p.x - 0.12 * tan(float(k) * PI / 12.0));
        if (d < best) best = d, hour = float(k);
      }
      float wide = abs(hour) == 3.0 ? 0.0045 : 0.0028;
      float line = smoothstep(wide + foot, wide - foot, best) * clamp(1.6 - foot / 0.01, 0.0, 1.0);
      g.alb = mix(g.alb, hour == 0.0 ? vec3(0.30, 0.04, 0.02) : vec3(0.035, 0.025, 0.018), line);
    }
  } else if (made == MT_CUGUT) {
    g.alb = vec3(0.52, 0.44, 0.27);
    g.rough = 0.35;
    g.glow = buildRing > 0.5 ? vec3(0.10, 0.08, 0.035) : vec3(0.0);  // the one that sings catches the light
  } else {
    g.alb = vec3(0.10, 0.105, 0.115);
    g.rough = 0.35;
    g.metal = 0.8;
  }
}
#endif
