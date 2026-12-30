// Deep space, as sky.frag draws it: the loose rocks round you, the belt they belong to, and what lies behind all of it, a band of
// stars with dark lanes, glowing gas and other galaxies. All of it hangs on the axes of the worlds, so it stays where it is while
// you turn and travel. Places in the belt come from the program (Game::rockNumbers): PL.floors, two each, the way to a rock's middle
// and the sine of half its width; then its seed, what it is, the fire left in it. 44: from the planet's middle to you (1000 km). 45:
// the axis of the belt, w: the fire left in the rock you stand on. 46: the seed of the world in two halves, the radius of the planet.
// 47: the inner and outer edge of the belt, what most of it is made of, how bright it is.

vec4 looseRock(vec3 d, vec4 A, vec4 B, float angle, inout float near_) {
  float mid = dot(d, A.xyz), wide = A.w * (1.0 + ROCKTOP), away = length(cross(d, A.xyz));
  if (mid <= 0.0 || away > wide + angle) return vec4(0.0);
  // in radii of the rock
  float D = 1.0 / A.w, top = 1.0 + ROCKTOP, b = mid * D, q = top * top - away * away * D * D, foot = angle * D;
  vec3 S = pc.g.day.xyz, C = A.xyz * D;
  uint seed = uint(B.x) ^ uint(PL.seed.x);
  int kind = int(B.y);
  if (foot > 0.25) {  // a few pixels: a grain of light
    float phase = 0.5 + 0.5 * dot(-A.xyz, S), cover = clamp(1.0 / (foot * foot) * 0.6, 0.0, 1.0);
    return vec4(rockColour(kind, seed, normalize(toWorld(-A.xyz)), 0.0, B.z).rgb * 6.0 * phase, cover * step(away, max(wide, 0.7 * angle)));
  }
  if (q <= 0.0) return vec4(0.0);
  q = sqrt(q);
  float t = max(b - q, 0.0), end = b + q, r = 0.0, h = 0.0;
  bool hit = false, onCut = false;
  // the laser cut it in two (Game::rockNumbers): only what lies beyond the plane is this half
  vec3 across = vec3(0.0);
  float off = 0.0, side = sign(B.w);
  if (side != 0.0) {
    int code = int(abs(B.w)) - 1;
    vec2 u = vec2(code & 255, code >> 8 & 255) / 127.5 - 1.0;
    across = vec3(u, 1.0 - abs(u.x) - abs(u.y));
    if (across.z < 0.0) across.xy = (1.0 - abs(u.yx)) * vec2(u.x >= 0.0 ? 1.0 : -1.0, u.y >= 0.0 ? 1.0 : -1.0);
    across = normalize(across) * side;
    off = (float(code >> 16) / 63.5 - 1.0) * side;
  }
  vec3 w = vec3(0.0);
  for (int i = 0; i < 56 && t < end; i++) {
    vec3 p = d * t - C;
    r = max(length(p), 1e-4);
    w = toWorld(p / r);
    h = 1.0 + rockShape(true, w, seed, 2).x;
    float f = r - h;
    if (side != 0.0) {
      float cut = off - dot(toWorld(p), across);
      onCut = cut > f;
      f = max(f, cut);
    }
    if (f < 0.002 + 0.5 * foot) {
      hit = true;
      break;
    }
    t += max(0.55 * f, 0.003);
  }
  if (!hit || t >= near_) return vec4(0.0);
  near_ = t;
  if (onCut) {  // the inside, smooth, with beds and grain; it glows until it has cooled, longest in the middle
    vec3 x = toWorld(d * t - C);
    vec3 Sw = toWorld(S), Vw = -toWorld(d);
    float beds = n3(vec3(dot(x, vec3(0.3, 0.9, 0.2)) * 9.0 + 1.6 * n3(x * 2.3), 1.0, 7.0)), grain = n3(x * 130.0) * clamp(0.02 / foot, 0.0, 1.0),
          vein = smoothstep(0.03, 0.0, abs(n3(x * 3.1 + 5.0) - 0.5)), mu = max(dot(-across, Sw), 0.0),
          crust = n3(x * 9.0 + 2.0 * n3(x * 21.0)), crack = abs(2.0 * n3(x * 14.0 + 1.5 * n3(x * 33.0)) - 1.0),
          // a dark skin forms on the melt, and it glows on in the cracks
          hot = B.z * (0.45 + 0.55 * smoothstep(1.0, 0.2, r)) * mix(1.15, 0.30 + 0.35 * crust, smoothstep(0.03, 0.20, crack) * smoothstep(1.0, 0.75, B.z));
    vec3 alb = mix(vec3(0.075, 0.068, 0.062), vec3(0.19, 0.17, 0.145), beds) * (0.8 + 0.5 * grain) + 0.16 * vein,
         shine = sunWhite() * 0.05 * raised(max(dot(-across, normalize(Sw + Vw)), 0.0), 40.0);
    return vec4(alb / PI * (sunWhite() * mu + 0.10) + shine + vec3(6.5, 1.55, 0.22) * hot * hot, 1.0);
  }
  vec4 y = rockShape(true, w, seed, 3);
  eBall = 1.0;
  eFresh = 0.0;
  eSeen = 1.0;
  for (int c = 0; c < 6; c++) {
    int k = CRAT[c];
    float f = MF[k], s = clamp(1.0 / (f * 9.0 * foot) - 0.6, 0.0, 1.0);
    if (s <= 0.0) continue;
    vec3 u = w * f, i = floor(u);
    y += craters(ivec3(i), u - i, f, OSEED[k] ^ seed) * s * (c < 2 ? 0.55 : 1.0);
  }
  eBall = RMOON;
  vec3 g = y.yzw - w * dot(y.yzw, w), N = normalize(w - g / h), Sw = toWorld(S), V = -toWorld(d);
  // rubble and cracks, as fine as the pixels are near
  float rough = 0.0, freq = 26.0;
  vec3 lean = vec3(0.0);
  [[dont_unroll]] for (int k = 0; k < 4; k++) {
    float s = clamp(1.6 - freq * foot * 2.2, 0.0, 1.0);
    if (s <= 0.0) break;
    float a;
    vec3 q = w * freq + 7.0 * float(k), b = n3Steps(q, q + 0.25, a);
    lean += s * (0.95 - 0.13 * float(k)) * (a - b);
    rough += s * 0.34 * (a - 0.5);
    freq *= 3.7;
  }
  N = normalize(N + lean - N * dot(N, lean));
  float mu = dot(N, Sw), over = 1.0;
  // its own shadow: a few steps towards the sun
  if (mu > 0.0)
    for (int i = 1; i < 5; i++) {
      vec3 p = w * (h + 0.01) + Sw * (0.10 * float(i) * float(i) * 0.5);
      float l = length(p);
      if (l > top) break;
      over = min(over, smoothstep(-0.02, 0.02, l - 1.0 - rockShape(true, p / l, seed, 2).x));
    }
  float n0 = latNoise(ivec3(0), w * 60.0, 1.0, seed).x * clamp(0.02 / foot, 0.0, 1.0);
  N = normalize(N + 0.25 * n0 * (V - N));
  vec4 c = rockColour(kind, seed, w, n0, side != 0.0 ? 0.0 : B.z);
  c.rgb *= 1.0 + rough;
  vec3 col = c.rgb / PI * (sunWhite() * max(mu, 0.0) * over * dustShine(mu, max(dot(N, V), 0.0), dot(Sw, V)) + 0.10) +
             vec3(6.5, 1.55, 0.22) * c.a * c.a;
  return vec4(col, 1.0);
}

// all of them. room: nothing behind this many radii is asked for
vec4 looseRocks(vec3 d, float angle) {
  vec4 o = vec4(0.0);
  float near_ = 1e9;
  [[dont_unroll]] for (int i = 0; i < PL.propN.w; i++) {  // the farthest first
    near_ = 1e9;
    vec4 c = looseRock(d, PL.floors[2 * i], PL.floors[2 * i + 1], angle, near_);
    if (c.a > 0.0) o = vec4(mix(o.rgb, c.rgb, c.a), o.a + c.a * (1.0 - o.a));
  }
  return o;
}

// the belt from far away: sunlit dust and stones too small to be seen one by one, in a flat ring round the planet
vec3 beltGlow(vec3 w) {
  vec3 p = PL.floors[44].xyz, axis = PL.floors[45].xyz;
  float k = dot(w, axis), h = dot(p, axis);
  if (abs(k) < 1e-4) return vec3(0.0);
  float t = -h / k;
  if (t <= 0.0) return vec3(0.0);
  vec3 x = p + w * t;
  float r = length(x);
  vec4 B = PL.floors[47];
  float wide = B.y - B.x, u = (r - B.x) / max(wide, 0.01);  // the glow reaches a little beyond the rocks
  if (u < -0.194 || u > 1.194) return vec3(0.0);
  float ring = smoothstep(-0.194, 0.222, u) * smoothstep(1.194, 0.722, u), q = 1.12 + 0.36 * u;
  vec3 e1 = normalize(cross(axis, vec3(1, 0, 0))), e2 = cross(e1, axis);  // two ways in its plane
  vec2 f = vec2(dot(x, e2), dot(x, e1));
  // a bright belt is a ring of fine dust, in many narrow lanes
  float a = bearing(f.y, f.x), fine = clamp(B.w - 1.0, 0.0, 1.0),
        lanes = (0.45 + 0.55 * vnoise(vec2(q * 60.0, 3.0 * sin(a)))) * mix(1.0, 0.25 + 1.5 * vnoise(vec2(q * 230.0, 5.0)), fine), clump = 0.6 + 0.8 * vnoise(vec2(q * 14.0, 9.0 * sin(a + 0.6) + 4.0)),
        grain = raised(vnoise(f * 330.0), 6.0);
  // the dust right beside you is too thin to be seen: it would only smear the sky
  ring *= smoothstep(0.03, 0.22, t);
  // in the shadow of the planet
  vec3 S = toWorld(pc.g.day.xyz);
  float on = dot(x, S);
  if (on < 0.0) ring *= smoothstep(0.985, 1.02, length(x - S * on) / max(PL.floors[46].z, 0.001));
  int kind = int(B.z);
  vec3 dust = kind == 1   ? vec3(0.25, 0.24, 0.25)
              : kind == 3 ? vec3(0.46, 0.25, 0.15)
              : kind == 4 ? vec3(0.34, 0.43, 0.54)
                          : vec3(0.34, 0.29, 0.24);
  return sunWhite() * 0.05 * dust * ring * (0.16 * B.w * lanes * mix(clump, 1.0, 0.6 * fine) + 1.3 * grain * ring) * min(1.0, 0.05 / max(abs(k), 0.02)) * 1.6;
}

// One faraway galaxy: a tilted disc with arms that wind out from a yellow middle. c: which way it lies, up: across its disc
vec3 farGalaxy(vec3 w, vec3 c, vec3 up, float wide, float arms, vec3 tint) {
  float m = dot(w, c);
  if (m < 1.0 - 1.4 * wide * wide) return vec3(0.0);
  vec3 q = (w - c * m) / wide, x = normalize(cross(up, c)), y = cross(c, x);
  float tilt = max(abs(dot(up, c)), 0.16);
  vec2 v = vec2(dot(q, x), dot(q, y) / tilt);
  float r = length(v);
  if (r > 1.6) return vec3(0.0);
  float a = bearing(v.y, v.x), wind = cos(arms * a - 7.0 * log(r + 0.06)), arm = raised(0.5 + 0.5 * wind, 2.2),
        fall = exp(-3.6 * r), knots = 0.55 + 0.9 * n3(vec3(v * 9.0, arms)), core = exp(-26.0 * r * r / (0.25 + tilt));
  return vec3(1.0, 0.80, 0.52) * core * 1.3 + tint * fall * (0.25 + 1.5 * arm * knots) * smoothstep(1.6, 1.0, r);
}

// the galaxy we are in, seen from inside, and what lies beyond it. see: how dark the sky in front of it is, 0 to 1
vec3 deepSky(vec3 w, float see) {
  const vec3 POLE = vec3(0.4685, 0.7497, -0.4674), HEART = vec3(-0.8786, 0.4549, -0.1510);
  float b = dot(w, POLE), l = dot(w, HEART);
  vec3 o = vec3(0.0);
  float near_ = exp(-b * b * 9.0);
  if (near_ > 0.03) {
    vec3 q = w * 3.1;
    float warp = n3(q + 11.0), big = n3(q * 2.1 + warp), mid = n3(q * 5.3 + 2.0 * big), fine = n3(q * 13.1 + 3.0 * mid), dots = n3(q * 34.0),
          clouds = 0.42 * big + 0.28 * mid + 0.18 * fine + 0.12 * dots, b1 = b + 0.10 * (warp - 0.5) + 0.02 * (mid - 0.5),
          hub = exp(-4.5 * (1.0 - l)), band = exp(-b1 * b1 * mix(110.0, 42.0, hub)) * (0.5 + 1.2 * hub),
          // the dust: threads along the middle, torn at their edges
          thread = 1.0 - abs(2.0 * mid - 1.0), lane = smoothstep(0.40, 0.66, 0.55 * big + 0.25 * thread + 0.20 * fine + 0.20 * exp(-b1 * b1 * 300.0)),
          dust = 1.0 - 0.92 * lane * exp(-b1 * b1 * 190.0), knots = clouds * clouds * 2.6;
    vec3 light = mix(vec3(0.50, 0.58, 0.86), vec3(1.05, 0.82, 0.58), clamp(0.2 + 0.8 * hub, 0.0, 1.0));
    light = mix(light * vec3(1.0, 0.72, 0.50), light, dust);  // what comes through the dust is red
    o += light * band * dust * (0.25 + 1.0 * knots) * 0.15;
    // stars too close together to be told apart: two sizes of grain
    for (int k = 0; k < 2; k++) {
      vec3 g = w * (k == 0 ? 420.0 : 950.0);
      ivec3 i = ivec3(floor(g));
      vec3 h = hash3(i.xy, i.z + 9000 + 77 * k), f = fract(g) - 0.5 - 0.3 * (h.zxy - 0.5);
      o += mix(vec3(0.75, 0.86, 1.15), vec3(1.15, 0.92, 0.72), h.z) * step(k == 0 ? 0.80 : 0.62, h.x) * raised(h.y, k == 0 ? 7.0 : 4.0) *
           smoothstep(0.30, 0.05, length(f)) * (band * dust + 0.06) * (k == 0 ? 1.6 : 0.8);
    }
    // where stars are born: red hydrogen in threads, and blue light on the dust round it
    float gas = smoothstep(0.52, 0.92, n3(w * 6.3 + 31.0)) * exp(-b * b * 60.0);
    if (gas > 0.0) {
      float curl = 0.6 * n3(w * 21.0 + 2.0 * warp) + 0.4 * n3(w * 55.0 + 3.0 * mid), rib = 1.0 - abs(2.0 * curl - 1.0);
      // thin at the edges, and threads all through it: an even patch of one colour looks like spilt paint
      vec3 glow = mix(vec3(0.24, 0.26, 0.36), vec3(0.46, 0.24, 0.24), smoothstep(0.25, 0.85, curl));
      o += glow * gas * gas * (0.15 + 1.1 * raised(rib, 3.0)) * (0.35 + 0.65 * fine) * dust * 0.13;
    }
  }
  o += farGalaxy(w, vec3(0.1961, 0.5883, 0.7845), vec3(0.6963, 0.6963, 0.1741), 0.055, 2.0, vec3(0.50, 0.62, 1.0)) * 0.55;
  o += farGalaxy(w, vec3(-0.5571, -0.3714, 0.7428), vec3(-0.4082, 0.4082, 0.8165), 0.030, 3.0, vec3(0.66, 0.70, 1.0)) * 0.50;
  o += farGalaxy(w, vec3(0.8242, 0.1374, -0.5494), vec3(0.0, 0.9806, 0.1961), 0.024, 2.0, vec3(0.90, 0.76, 0.72)) * 0.45;
  return o * see;
}
