// What the menus are made of, worked out per pixel: wet slate in a bronze frame, grooves cut into it, keys of slate, and rippled
// sand for what is chosen. ui.frag includes this file, and the start menu has the same words in its own shader (ui.h):
// build.bat makes obj\uimatter.inc of it. p: units from the upper left corner of the shape, size: how large it is
const int M_SLAB = 0, M_PLATE = 1, M_WELL = 2, M_KEY = 3, M_SAND = 4, M_GROOVE = 5, M_RULE = 6, M_KNOB = 7,
          M_GLOBE = 8;  // and on: one for each world, see mGlobe
const vec3 M_LIGHT = vec3(-0.42, -0.62, 0.66);

float mHash(vec2 c) {
  uvec2 q = uvec2(ivec2(c) + 32768);
  uint n = q.x * 1597334677u ^ q.y * 3812015801u;
  n = (n ^ (n >> 15)) * 2246822519u;
  n ^= n >> 13;
  return float(n >> 8) / 16777215.0;
}

float mNoise(vec2 p) {
  vec2 c = floor(p), f = p - c;
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mHash(c), mHash(c + vec2(1, 0)), f.x), mix(mHash(c + vec2(0, 1)), mHash(c + vec2(1, 1)), f.x), f.y);
}

float mCloud(vec2 p) {
  float s = 0.0, a = 0.5;
  for (int i = 0; i < 4; i++) {
    s += a * mNoise(p);
    p = vec2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * 2.03 + 17.0;
    a *= 0.5;
  }
  return s / 0.9375;
}

// how far inside a box with round corners
float mIn(vec2 p, vec2 size, float r) {
  vec2 q = abs(p - 0.5 * size) - 0.5 * size + r;
  return r - length(max(q, 0.0)) - min(max(q.x, q.y), 0.0);
}

// slate splits along its beds: broad flat steps with thin broken edges, and a fine grain
float mSlate(vec2 p) {
  float k = 6.0 * mCloud(p * vec2(0.0065, 0.017)) + 0.25 * mNoise(p * 0.11), f = fract(k);
  return 0.85 * (floor(k) + smoothstep(0.0, 0.16, f)) + 0.45 * mNoise(p * vec2(0.22, 0.5)) + 0.22 * mNoise(p * 1.3);
}

// the wind's ripples, steep on one side
float mRipple(vec2 p) {
  float k = p.y * 0.105 + 0.030 * p.x + 1.5 * mNoise(p * vec2(0.012, 0.03)) + 0.35 * mNoise(p * 0.07), f = fract(k);
  return f < 0.68 ? smoothstep(0.0, 0.68, f) : smoothstep(1.0, 0.68, f);
}

float mBronze(vec2 p) { return 0.55 * mNoise(p * 0.45) + 0.18 * mNoise(p * 1.7); }

// frame: how wide the bronze round a slab is, corner: how far the plates in its corners reach
float mHigh(int kind, vec2 p, vec2 size, float frame, float corner, vec2 seed) {
  float in_ = mIn(p, size, kind == M_SLAB ? 12.0 : 7.0);
  if (kind <= M_PLATE) {
    vec2 m = min(p, size - p);
    float t = clamp(in_ / frame, 0.0, 1.0), h = -3.0, plate = corner - m.x - m.y;
    if (in_ < frame) h = 0.62 * frame * sqrt(max(0.0, 1.0 - (2.0 * t - 1.0) * (2.0 * t - 1.0))) + mBronze(p + seed);
    else h += mSlate(p + seed);
    if (corner > 0.0 && plate > -1.5) {
      h = max(h, 2.6 * smoothstep(-1.5, 1.0, plate) + mBronze(p + seed));
      float rivet = length(m - vec2(0.36 * corner)) / 4.0;
      if (rivet < 1.0) h += 3.4 * sqrt(1.0 - rivet * rivet);
    }
    return h;
  }
  if (kind == M_KEY) return 2.6 * smoothstep(0.0, 3.2, in_) + 0.55 * mSlate(p * 1.25 + seed);
  if (kind == M_SAND) return 2.8 * smoothstep(0.0, 3.4, in_) + 0.95 * mRipple(p + seed) + 0.5 * mNoise(p * 1.9 + seed);
  if (kind == M_KNOB) {
    float d = length(p - 0.5 * size) / (0.5 * size.x);
    return 0.30 * size.x * sqrt(max(0.0, 1.0 - d * d)) + 0.5 * mBronze(p + seed);
  }
  return -2.4 * smoothstep(0.0, 3.0, in_) + 0.35 * mSlate(p + seed);
}

// the worlds you can go to, as small globes. which: 0 Zaluskia, 1 the homestead, 2 the large planet, 3 the moon, 4 Rime,
// 5 Ember, 6 a stone of the belt
vec4 mGlobe(int which, float heat, vec2 p, vec2 size, float dot_) {
  float R = 0.5 * size.x - 3.0;
  vec2 q = (p - 0.5 * size) / R;
  float d = length(q);
  if (which == 6) d /= 0.84 + 0.30 * (mNoise(q * 1.7 + 4.0) - 0.5) + 0.07 * mNoise(q * 6.0 + 9.0);
  float cover = clamp((1.0 - d) * R / dot_ + 0.5, 0.0, 1.0);
  vec3 air = which == 0 ? vec3(0.62, 0.72, 0.42) : which == 1 || which == 2 ? vec3(0.35, 0.66, 0.92) : which == 4 ? vec3(0.62, 0.82, 0.95)
             : which == 5 ? vec3(0.95, 0.40, 0.16) : vec3(0.0);
  if (cover <= 0.0) return vec4(air, air.x > 0.0 ? 0.42 * smoothstep(1.0 + 3.0 / R, 1.0, d) : 0.0);
  float z = sqrt(max(0.0, 1.0 - min(d, 1.0) * min(d, 1.0)));
  vec3 n = vec3(q, z);
  vec2 s = q * (1.0 + 0.55 * (1.0 - z)) * 1.9 + vec2(3.7 * float(which) + 11.0, 5.3);  // the skin, drawn together at the rim
  float land = mCloud(s * 1.15), fine = mCloud(s * 4.3 + 30.0), lit = max(dot(n, normalize(M_LIGHT)), 0.0);
  float wet = 0.0;
  vec3 c;
  if (which == 0) {
    c = mix(vec3(0.105, 0.215, 0.080), vec3(0.330, 0.390, 0.160), fine);
    c = mix(c, vec3(0.060, 0.120, 0.105), wet = smoothstep(0.47, 0.42, land));
    c = mix(c, vec3(0.470, 0.420, 0.300), smoothstep(0.62, 0.72, land));
  } else if (which == 1 || which == 2) {
    float shore = land - 0.50;
    wet = smoothstep(0.015, -0.015, shore);
    c = mix(mix(vec3(0.140, 0.340, 0.130), vec3(0.560, 0.500, 0.270), smoothstep(0.35, 0.65, fine)), vec3(0.035, 0.170, 0.330), wet);
    c = mix(c, vec3(0.100, 0.480, 0.520), wet * smoothstep(-0.075, -0.010, shore));
    c = mix(c, vec3(0.930, 0.950, 0.960), smoothstep(0.80, 0.90, abs(q.y) + 0.12 * fine));
    c = mix(c, vec3(0.960), 0.85 * smoothstep(0.53, 0.68, mCloud(s * vec2(1.6, 3.4) + 70.0)));
  } else if (which == 3 || which == 6) {
    c = which == 3 ? mix(vec3(0.470, 0.465, 0.450), vec3(0.740, 0.730, 0.700), smoothstep(0.40, 0.58, land))
                   : mix(vec3(0.250, 0.215, 0.190), vec3(0.500, 0.430, 0.360), fine);
    // craters: one in each square, dark on the side of the light and bright on the other
    for (int k = 0; k < 2; k++) {
      vec2 g = s * (k == 0 ? 1.7 : 3.9) + 7.0 * float(k), cell = floor(g);
      vec2 o = g - cell - 0.5 - 0.35 * (vec2(mHash(cell + 3.0), mHash(cell + 71.0)) - 0.5);
      float r = 0.16 + 0.17 * mHash(cell + 23.0), l = length(o) / r;
      if (l < 1.25) c *= 1.0 + (l < 1.0 ? 0.55 * dot(o / r, vec2(0.56, 0.83)) * l : 0.12);
    }
  } else if (which == 4) {
    vec2 b = floor(s * 6.0) / 6.0;  // a world of cubes
    float h = mCloud(b * 1.15);
    c = mix(vec3(0.300, 0.560, 0.720), vec3(0.900, 0.950, 0.980), smoothstep(0.40, 0.52, h));
    c = mix(c, vec3(0.130, 0.290, 0.250), step(0.60, h));
    c *= 0.92 + 0.12 * mHash(floor(s * 6.0));
  } else {
    vec2 b = floor(s * 6.0) / 6.0;
    float h = mCloud(b * 1.35);
    c = mix(vec3(0.090, 0.070, 0.070), vec3(0.230, 0.175, 0.160), h) * (0.85 + 0.3 * mHash(floor(s * 6.0)));
    if (h < 0.44) return vec4(mix(vec3(0.98, 0.60, 0.14), vec3(0.86, 0.22, 0.05), smoothstep(0.30, 0.44, h)) * (0.45 + 0.65 * z), cover);
  }
  c *= 0.10 + 1.10 * lit;
  float glint = max(dot(n, normalize(normalize(M_LIGHT) + vec3(0.0, 0.0, 1.0))), 0.0);
  glint *= glint;
  glint *= glint;
  glint *= glint;
  c += vec3(0.75) * wet * glint * glint * glint;
  c += air * (1.0 - z) * (1.0 - z) * (0.25 + 0.75 * lit);
  if (which == 1) {  // somebody lives there
    float l = length(q - vec2(0.34, 0.36)) * R;
    c = mix(c, vec3(1.0, 0.78, 0.36), clamp(2.6 - l, 0.0, 1.0) + 0.35 * clamp(1.0 - l / 8.0, 0.0, 1.0));
  }
  return vec4(clamp(c * (1.0 + 0.15 * heat), 0.0, 1.0), cover);
}

// heat: how much the mouse, or being chosen, lights it up. dot_: units in one dot of the screen
vec4 uiMatter(int kind, float heat, vec2 p, vec2 size, float seed_, float dot_) {
  if (kind >= M_GLOBE) return mGlobe(kind - M_GLOBE, heat, p, size, dot_);
  if (kind == M_RULE) {  // a line engraved across a slab, thinning out at its ends
    float y = p.y - 0.5 * size.y, ends = smoothstep(0.0, 26.0, min(p.x, size.x - p.x));
    float dark = smoothstep(1.0 + dot_, 0.4, abs(y + 0.5)), light = smoothstep(0.9 + dot_, 0.3, abs(y - 1.1));
    return dark >= light ? vec4(0.005, 0.014, 0.018, 0.85 * dark * ends) : vec4(0.45, 0.60, 0.62, 0.26 * light * ends);
  }
  vec2 seed = vec2(seed_ * 137.0, seed_ * 59.0);
  float r = kind == M_SLAB ? 12.0 : 7.0, frame = kind == M_SLAB ? 8.0 : 3.6, corner = kind == M_SLAB ? 30.0 : 0.0,
        in_ = kind == M_KNOB ? 0.5 * size.x - length(p - 0.5 * size) : mIn(p, size, r),
        cover = clamp(in_ / dot_ + 0.5, 0.0, 1.0);
  bool stands = kind <= M_PLATE || kind == M_KEY || kind == M_SAND || kind == M_KNOB;
  if (cover <= 0.0) {  // its shadow on what lies below
    if (!stands) return vec4(0.0);
    float far = kind == M_SLAB ? 20.0 : kind == M_PLATE ? 10.0 : 3.0;
    vec2 q = p - vec2(0.12, 0.30) * far;
    float d = kind == M_KNOB ? 0.5 * size.x - length(q - 0.5 * size) : mIn(q, size, r), k = clamp(1.0 + d / far, 0.0, 1.0);
    return vec4(0.0, 0.006, 0.010, 0.55 * k * k);
  }
  float e = max(0.45, dot_), h = mHigh(kind, p, size, frame, corner, seed);
  vec3 n = normalize(vec3(h - mHigh(kind, p + vec2(e, 0.0), size, frame, corner, seed),
                          h - mHigh(kind, p + vec2(0.0, e), size, frame, corner, seed), 1.35 * e)),
       L = normalize(M_LIGHT), H = normalize(L + vec3(0.0, 0.0, 1.0));
  float lit = max(dot(n, L), 0.0) / L.z, shine = max(dot(n, H), 0.0);
  shine *= shine;
  shine *= shine;
  shine *= shine;
  vec2 m = min(p, size - p);
  bool bronze = kind == M_KNOB || kind <= M_PLATE && (in_ < frame || corner - m.x - m.y > 0.0);
  vec3 c;
  if (bronze) {
    float worn = mCloud(p * 0.055 + seed), low = smoothstep(0.50, 0.72, worn) * (kind == M_KNOB ? 0.25 : 0.85);
    c = mix(vec3(0.405, 0.275, 0.135), vec3(0.560, 0.405, 0.205), mNoise(p * 0.21 + seed));
    c = mix(c, vec3(0.125, 0.300, 0.270), low);  // green where nobody rubs it
    c = c * (0.18 + 0.86 * lit) + vec3(1.0, 0.80, 0.50) * shine * shine * (0.55 - 0.40 * low);
    c = mix(c, vec3(1.0, 0.86, 0.60), 0.35 * heat);
  } else if (kind == M_SAND) {
    float grain = mHash(floor(p * 1.6) + seed), wave = mRipple(p + seed);
    c = mix(vec3(0.800, 0.585, 0.320), vec3(0.985, 0.800, 0.480), 0.52 + 0.48 * wave);
    c *= 0.93 + 0.11 * grain;
    c *= 0.48 + 0.54 * lit;
    if (grain > 0.985) c += 0.16;  // a flake of mica
    c = mix(c, vec3(1.0, 0.93, 0.74), 0.38 * heat);
  } else {
    float bed = mCloud(p * vec2(0.0065, 0.017) + seed * 0.01), vein = abs(mCloud(p * vec2(0.011, 0.016) + 40.0 + seed) - 0.5);
    c = mix(vec3(0.036, 0.088, 0.108), vec3(0.070, 0.142, 0.164), bed);
    c = mix(c, vec3(0.085, 0.120, 0.125), 0.5 * mNoise(p * 0.05 + 9.0 + seed));
    if (kind <= M_PLATE) c += vec3(0.050, 0.066, 0.064) * smoothstep(0.012, 0.0, vein);  // a thread of quartz
    if (kind == M_KEY) c = mix(c * 1.75, vec3(0.170, 0.335, 0.375), 0.60 * heat);
    if (kind == M_WELL) c *= 0.62;
    if (kind == M_GROOVE) c = mix(c * 0.40, vec3(0.115, 0.235, 0.265), 0.45 * heat);
    c *= 0.34 + 0.68 * lit;
    c += vec3(0.30, 0.42, 0.44) * shine * shine * 0.20;
    if (kind <= M_PLATE) {  // the frame throws its shadow on the stone
      float over_ = min(mIn(p + 7.0 * L.xy, size, r) - frame, 0.75 * (m.x + m.y + 5.0 * (L.x + L.y) - corner));
      c *= mix(0.42, 1.0, smoothstep(-2.0, 9.0, over_));
    } else if (kind != M_KEY) c *= mix(0.45, 1.0, smoothstep(0.0, 7.0, mIn(p + 5.0 * L.xy, size, r)));
  }
  return vec4(clamp(c, 0.0, 1.0), cover);
}
