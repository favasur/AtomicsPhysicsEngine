# Planetary Tectonics, Volcanism & Volcanic Vortex Rings — Physics Spec

## 0. Global Conventions & Radius-Invariance Rules

- **SI units everywhere** unless explicitly marked dimensionless (`1`):
  - Length: `m`
  - Time: `s`
  - Temperature: `K` (never pass Celsius into any formula)
  - Pressure / Stress / Modulus: `Pa` (convert to `GPa` via `* 1e-9` for debug logs only)
  - Density: `kg / m^3`
  - Dynamic viscosity: `Pa * s`
  - Force per unit trench length: `N / m`
  - Seismic moment: `N * m`
  - Circulation: `m^2 / s`
  - Hydrodynamic impulse: `kg * m^2 / s`
- **Interior lookup interface:** Query radial state via normalized depth `x` using:
  `model.sampleInterior(n, model.radiusM() * (1.0 - x))`
  which provides `densityKgM3`, `pressurePa`, `gravityMps2`, `temperatureK`, `meltFraction`, and `phase`.
- **Radius-invariance requirement (`s120` vs `s600`):**
  - Let `R_p = std::max(model.radiusM(), 1.0)` (`m`).
  - Normalize all spatial lengths (fault patch length, slab depth/length `L`, slip deficit `u`, conduit depth, chamber radius, lava runout distance, vortex ring major radius `R`, core radius `a`, vent radius `R_v`, climb distance `s`) by `R_p` so geometric ratios stay identical across planet radii.
  - Express lithostatic/solidus pressure in dimensionless units `P_dim = P / std::max(rho_0 * g * R_p, 1.0)` when scaling across planets of different radii.
  - Feed local `g` (`gravityMps2`) and `T(x)` (`temperatureK`) from `sampleInterior(...)` instead of hard-coding Earth kilometer depths.

---

## 1. Faults & Brittle Failure (Mohr–Coulomb)

### 1.1 Failure Criterion
Rock breaks when shear stress `tau` (`Pa`) along a fault plane exceeds critical shear stress `tau_crit` (`Pa`):

```text
tau_crit = C + mu_s * std::max(0.0, sigma_n - P_f)
```

- `C`: rock cohesion (`Pa`).
- `mu_s`: static friction coefficient (`1`), default range `0.6` to `0.85` for dry rock (Byerlee's law).
- `sigma_n`: compressive normal stress across the fault (`Pa`).
- `P_f`: pore-fluid pressure (`Pa`), which pushes fault walls apart and lowers effective normal stress `sigma_n - P_f`.

### 1.2 Anderson Fault Classification & Dip Angle
Order the three principal compressive stresses `sigma_1 >= sigma_2 >= sigma_3` (`Pa`). Compute the angle `theta` from `sigma_1`:

```text
theta = 0.5 * std::atan(1.0 / std::max(mu_s, 1e-4))   // radians (~30 deg from sigma_1 for mu_s ~ 0.6)
```

Classify fault style by which principal stress is vertical:
1. **Normal fault (extensional):** `sigma_1` is vertical; crust pulls apart and dips steeply (~`60 deg` from horizontal).
2. **Thrust / reverse fault (compressional):** `sigma_3` is vertical; crust squeezes together and dips shallowly (~`30 deg` from horizontal).
3. **Strike-slip fault (transform):** `sigma_2` is vertical; plates slide sideways along a near-vertical plane (~`90 deg` from horizontal).

### 1.3 Brittle-to-Ductile Cutoff
At depth, heat lets rock flow instead of snapping. Cap fault strength using temperature `T(z)` (`K`) from `sampleInterior(...)` and strain rate `eps_dot` (`1 / s`):

```text
tau_max(z) = std::min(tau_crit(z), tau_ductile(T, eps_dot))
```

- Earthquakes naturally shut off below the brittle-ductile transition, around `300` to `450 degC` (`573.15` to `723.15 K`) in continental crust.

---

## 2. Subduction Mechanics (Slab Pull vs. Bending)

### 2.1 Thermal Age & Lithosphere Thickness (Half-Space Cooling)
As oceanic crust moves away from a ridge for thermal age `t >= 0` (`s`), it cools and thickens:

```text
h(t) = 2.32 * std::sqrt(kappa * std::max(t, 0.0))
```

- `kappa`: thermal diffusivity (`m^2 / s`), default `1e-6`.
- Young crust (small `h`) stays buoyant and resists sinking; old crust (large `h`) becomes dense and sinks readily.

### 2.2 Slab Pull Force (per unit trench length, `N / m`)
```text
delta_rho = rho_m * alpha * delta_T
F_sp      = delta_rho * g * h * L * std::sin(delta)
```

- `rho_m`: surrounding mantle density (`kg / m^3`) from `sampleInterior(...)`.
- `alpha`: volumetric thermal expansion coefficient (`1 / K`).
- `delta_T`: slab-to-mantle temperature contrast `T_mantle - T_slab` (`K`).
- `g`: local gravitational acceleration (`m / s^2`) from `sampleInterior(...)`.
- `h`: slab thickness (`m`).
- `L`: subducted slab length (`m`), scaled proportionally to `R_p`.
- `delta`: slab dip angle (`radians`), clamped to `(0.0, pi / 2.0]`.

### 2.3 Resisting Forces & Sinking Speed
Balance `F_sp` against bending resistance at the trench `F_b` and viscous mantle drag `F_d` (all per unit trench length, `N / m`):

```text
F_b    propto E * h^3 / std::max(R_b^3, 1e-6)
F_d    propto eta * v_sink
F_sp   = F_b + F_d
v_sink = std::max(0.0, (F_sp - F_b) / std::max(c_d * eta, 1e-6))
```

- `E`: elastic Young's modulus of the slab (`Pa`).
- `R_b`: trench bend radius (`m`), scaled proportionally to `R_p`.
- `eta`: mantle dynamic viscosity (`Pa * s`).
- `c_d`: dimensionless geometric drag proportionality factor (`1`).

### 2.4 Wadati–Benioff Deep Earthquakes
- Track slab core temperature `T_slab` separately as the slab descends.
- Even when surrounding mantle is ductile, the cold core of the slab remains brittle down to an Earth-equivalent depth of `~660 km` (`6.6e5 m`, scaled by planet radius `R_p` and gravity `g`), producing deep-focus earthquakes along the dipping slab plane.

---

## 3. Earthquakes & Slip Scaling

### 3.1 Slip Deficit Evolution
Each fault patch stores a slip deficit `u` (`m`) updated from relative plate velocity `v_pl` (`m / s`) and patch slip velocity `v_slip` (`m / s`):

```text
du / dt = v_pl - v_slip
```

### 3.2 Triggering Option A — Fast Stick-Slip (Burridge–Knopoff)
- Shear stress accumulates linearly with effective spring stiffness `k` (`Pa / m`):
  ```text
  tau = k * u
  ```
- When `tau >= tau_crit` (capped by `tau_max(z)`):
  1. Drop friction from static `mu_s` to dynamic `mu_d` (`0.0 <= mu_d < mu_s`).
  2. Slip until `tau` drops to the arrest stress `tau_arr`.
  3. Transfer a fraction `f_transfer` (`0 < f_transfer < 1`) of the stress drop `delta_tau = std::max(0.0, tau_before - tau_arr)` to neighboring fault patches to produce foreshock and aftershock cascades.

### 3.3 Triggering Option B — Smooth Nucleation (Rate-and-State Friction)
Replace constant friction with velocity- and state-dependent friction:

```text
mu(V, theta_s) = mu_0
               + a * std::log(std::max(V, V_min) / std::max(V_0, 1e-18))
               + b * std::log(std::max(V_0 * theta_s, 1e-18) / std::max(D_c, 1e-12))
```

- `mu_0`: reference friction coefficient (`1`).
- `V`: slip speed (`m / s`), floored at `V_min > 0` (e.g., `1e-12 m / s`) to prevent `log(0)`.
- `V_0`: reference slip speed (`m / s`, `> 0`).
- `theta_s`: contact state age (`s`, `> 0`).
- `D_c`: critical slip distance (`m`, `> 0`).
- `a`, `b`: dimensionless rate-and-state parameters (`1`):
  - Patches with `a - b < 0` are velocity-weakening and nucleate unstable earthquakes.
  - Patches with `a - b > 0` are velocity-strengthening and creep aseismically.

### 3.4 Seismic Moment & Moment Magnitude
For a connected ruptured cluster of patches with total rupture area `A` (`m^2`) and mean slip `D_bar` (`m`):

```text
M_0 = G * A * D_bar                                    // N * m
M_w = (2.0 / 3.0) * std::log10(std::max(M_0, 1.0)) - 6.07
```

- `G`: crustal shear modulus (`Pa`), default `30e9` (`30 GPa`).

---

## 4. Volcanoes & Magma Systems

### 4.1 Solidus & Three Melting Triggers
Mantle rock stays solid until local temperature `T` (`K`) exceeds the pressure- and water-dependent solidus `T_sol(P, w)` (`K`):

```text
T_sol(P, w) = T_0 + alpha_P * P - beta_P * P * P - gamma_w * std::pow(std::max(w, 0.0), 0.75)
```

- `P`: local pressure (`Pa`) from `sampleInterior(...)` (or normalized lithostatic pressure `P / (rho_0 * g * R_p)` with appropriately scaled `alpha_P`, `beta_P`).
- `w`: water mass fraction (`1`, clamped to `[0.0, 1.0]`).
- `T_0` (`K`), `alpha_P` (`K / Pa`), `beta_P` (`K / Pa^2`), `gamma_w` (`K`): solidus fit coefficients.
- Trigger regimes:
  1. **Decompression melting (divergent ridges & hotspots):** Hot rock ascends rapidly, retaining heat while `P` drops so `T > T_sol(P, 0)`. Generates low-water, fluid **basaltic** magma (shield volcanoes and rift fissures).
  2. **Flux melting (subduction zones):** Descending slab releases trapped water into the overlying mantle wedge. Increasing `w` lowers `T_sol` via `-gamma_w * w^0.75` without extra heating, producing wet, gas-rich **andesitic to rhyolitic** magma (steep stratovolcanoes).
  3. **Melt fraction update:**
     ```text
     phi = std::clamp((T - T_sol) / std::max(T_liq - T_sol, 1.0), 0.0, 1.0)
     ```
     Once `phi` exceeds the percolation threshold `phi_perc` (range `0.01` to `0.03`), melt drains upward into crustal storage.

### 4.2 Magma Ascent, Chamber Overpressure & Caldera Collapse
Model each volcanic vent with a shallow magma chamber of volume `V` (`m^3`) and elastic wall compressibility `beta_c` (`1 / Pa`):

```text
d(delta_P) / dt = (Q_in - Q_out) / std::max(beta_c * V, 1e-12)
```

- **Buoyancy supply rate `Q_in` (`m^3 / s`):** Driven by density contrast `delta_rho = rho_rock - rho_magma > 0`, scaling as:
  ```text
  Q_in propto (delta_rho * g * k_perm) / std::max(eta_m, 1e-3)
  ```
  where `k_perm` is rock permeability (`m^2`) and `eta_m` is magma dynamic viscosity (`Pa * s`).
- **Eruption trigger:** A dike opens to the surface when overpressure `delta_P` exceeds local crustal tensile strength `T_s`, default range `1e6` to `10e6 Pa` (`1` to `10 MPa`).
- **Eruption outflow & arrest:** While erupting,
  ```text
  Q_out propto std::max(0.0, delta_P) / std::max(eta_m, 1e-3)
  ```
  Stop eruption when `delta_P < delta_P_close` (closure threshold, `Pa`).
- **Caldera collapse:** If a large eruption drains `delta_P` sufficiently negative that the chamber roof loses support (`delta_P <= delta_P_collapse < 0`), lower the vent elevation into a circular basin and reset the chamber ceiling.

### 4.3 Viscosity, Gas Exsolution & Eruption Style
Track silica mass fraction x_SiO2 (range 0.48 for basalt up to 0.72 for rhyolite) and dissolved water/volatile mass fraction w (1):
• Arrhenius viscosity (Pa * s):text
eta_m(T, x_SiO2, w) = eta_0 * std::exp(E_a(x_SiO2, w) / std::max(R_gas * T, 1.0))

	• R_gas = 8.314462618 J / (mol * K) (universal gas constant).
	• Target viscosity orders of magnitude:
		• Basalt (x_SiO2 ~ 0.48): 1e1 to 1e3 Pa * s (bubbles escape calmly).
		• Rhyolite (x_SiO2 ~ 0.72): 1e6 to 1e9 Pa * s (traps expanding gas).
• Henry's-law volatile solubility:text
w_sat(P) = s_sol * std::sqrt(std::max(P, 0.0))
w_exsol  = std::max(0.0, w - w_sat(P))
where s_sol has units Pa^(-1/2). Any excess w_exsol exsolves into gas bubbles.
• Fragmentation switch: Track gas volume fraction alpha_g ([0.0, 1.0]) in the upper conduit:
	• alpha_g < 0.70 to 0.75: Effusive eruption (lava flows spreading into broad shields).
	• alpha_g >= 0.70 to 0.75: Explosive eruption (coalescing bubbles fragment magma into an ash column, pyroclastic density currents, and a steep cone).

4.4 Landform Deposition Slope

Deposit erupted volume onto the terrain heightfield using a viscosity-linked angle of repose:
• Runny basalt shields: 3 deg to 10 deg.
• Viscous lava + ash stratovolcanoes: 25 deg to 35 deg.

5. Volcanic Vortex Rings (Steam Rings)

Simulate each ring as a lightweight 1D state (position, major radius R, core radius a, circulation Gamma, impulse I, temperature T_r, water-vapor mass fraction q_r) rather than a 3D CFD grid.

5.1 Pinch-Off Trigger & Initial Conditions

Emit a ring only when a near-circular vent of radius R_v (diameter D = 2.0 * R_v) fires a short, clean gas slug (e.g., transient alpha_g spike in low-viscosity basaltic magma without shattering the conduit into an ash eruption):
D   = std::max(2.0 * R_v, 1e-4)
L_s = U_0 * delta_t                  // slug length (m) for jet speed U_0 (m/s) and duration delta_t (s)
FN  = L_s / D                        // formation number (dimensionless)
• Formation-number gate (Gharib, Rambod & Shariff):
	• Clean pinch-off occurs at FN around 3.6 to 4.5.
	• If FN << 1.0, the puff dissipates immediately without forming a ring.
	• If FN > 4.5, cap the ring's slug at L_s_ring = FN_max * D (FN_max in [3.6, 4.5]) and send any remaining gas into a standard buoyant plume.
• Initial ring state:text
Gamma_0 = 0.5 * U_0 * U_0 * delta_t      // equivalently 0.5 * U_0 * L_s_ring (m^2 / s)
R_0     = c_R * R_v                      // c_R in [1.0, 1.2] (m)
a_0     = c_a * R_0                      // c_a in [0.15, 0.25] (m)
I_0     = pi * rho_amb * Gamma_0 * R_0 * R_0

5.2 Self-Propulsion, Entrainment, Buoyancy & Breakdown

At each step dt (s):
1. Kelvin–Saffman self-induced climb speed (m / s):text
ratio  = std::max(8.0 * R / std::max(a, 1e-6), 1.3)   // keeps ln(8R/a) - 0.25 > 0
U_ring = (Gamma / (4.0 * pi * std::max(R, 1e-6))) * (std::log(ratio) - 0.25)
2. Linear radius entrainment: As climb path length s (m) increases by ds = std::max(U_ring, 0.0) * dt:text
R = R_0 + alpha_e * s
with entrainment coefficient alpha_e in [0.01, 0.03] (dimensionless).
3. Torus volume & buoyant impulse update:text
V_ring = 2.0 * pi * pi * R * a * a                    // m^3
dI_dt  = (rho_amb - rho_ring) * g * V_ring            // kg * m^2 / s^2
I      = std::max(0.0, I + dI_dt * dt)
Gamma  = I / std::max(pi * rho_amb * R * R, 1e-9)     // m^2 / s
4. Wind drift, shear tilt & dissipation:
	• Advect ring center by local wind velocity v_wind(z) (m / s) plus vertical U_ring.
	• Tilt ring axis proportionally to vertical wind shear d(v_wind) / dz (1 / s).
	• Despawn/dissolve the ring once core slenderness a / std::max(R, 1e-6) >= 0.45 or std::fabs(Gamma) < Gamma_min.

5.3 Steam Condensation (Visible White Halo)

Mix ring temperature T_r (K) and water-vapor mass fraction q_r ([0.0, 1.0]) with ambient air (T_amb(z) in K, q_amb(z) in [0.0, 1.0]) proportionally to newly entrained volume as V_ring grows.
Compute saturation vapor pressure e_s(T_r) (Pa) using Magnus–Tetens (T_r must be in Kelvin, clamped above 31.0 K to avoid division by zero):
T_safe = std::max(T_r, 31.0)
e_s    = 610.94 * std::exp((17.625 * (T_safe - 273.15)) / (T_safe - 30.11))   // Pa
Convert e_s to saturation specific humidity q_sat(T_r, P_amb) using ambient pressure P_amb (Pa) and molar mass ratio eps = M_w / M_air (~0.622 for Earth-like air, parameterized by planet atmosphere):
e_clamped = std::min(e_s, 0.99 * std::max(P_amb, 1.0))
q_sat     = (eps * e_clamped) / std::max(P_amb - (1.0 - eps) * e_clamped, 1e-6)
q_cond    = std::max(0.0, q_r - q_sat)    // condensed liquid cloud fraction driving opacity
This produces a ring that exits nearly transparent above the crater rim, flashes bright white as it cools below dew point, and fades smoothly back into clear air as dry ambient air mixes in.



6. Realistic landslides

Both long-lasting rain and earthquakes should trigger landslides through the exact same Mohr–Coulomb strength equation you already have in Section 1, just by pushing different terms over the edge. Rain raises pore-fluid pressure \(P_{f}\) (which weakens friction), while earthquakes add a sudden horizontal inertial force (Newmark sliding block) and shake loose water-saturated soil.

1. Infinite-Slope Stability (Factor of Safety FS)

For any soil or regolith patch of vertical thickness H (m) resting on a slope of angle beta (radians), compute the ratio of resisting shear strength to driving shear stress:
sigma_n = rho_s * g * H * cos(beta) * cos(beta)       // normal stress (Pa)
tau_drv = rho_s * g * H * sin(beta) * cos(beta)       // downslope shear stress (Pa)
P_f     = rho_w * g * h_w * cos(beta) * cos(beta)     // pore-water pressure (Pa)

tau_res = C_eff + mu_s * std::max(0.0, sigma_n - P_f)
FS      = tau_res / std::max(tau_drv, 1.0)            // dimensionless
• Units & inputs: rho_s is bulk soil/regolith density (kg / m^3, typically 1600 to 2100), rho_w is liquid water density (1000 kg / m^3), h_w is perched water-table height inside the soil layer (0.0 <= h_w <= H, in m), g is local gravity (m / s^2) from sampleInterior(...), C_eff is effective cohesion including tree roots (Pa, e.g., 2000 to 15000 Pa), and mu_s = tan(phi_fric) is static friction (1, matching your Section 1 mu_s).
• Stability switch: FS > 1.0 stays put; FS <= 1.0 starts sliding. Notice that cutting trees on a steep slope drops root cohesion inside C_eff, making logged hillsides fail much sooner.

2. Long-Lasting Rain Trigger (Infiltration -> Rising h_w)

Short cloudbursts mostly run off the surface; multi-day rain soaks down until it hits less-permeable bedrock (your geology.h strata boundary) and builds a perched water layer h_w:
dh_w / dt = (I_infil - K_sat * std::sin(beta)) / std::max(n_eff, 0.05)
h_w       = std::clamp(h_w, 0.0, H)
• I_infil is infiltration rate (m / s, capped at rainfall rate or saturated hydraulic conductivity K_sat), K_sat (m / s) drains water laterally downslope along the bedrock contact, and n_eff (1, typically 0.15 to 0.35) is drainable porosity.
• When h_w approaches H (full saturation), P_f cancels roughly half of sigma_n (since rho_w / rho_s ≈ 0.5), cutting frictional resistance nearly in half even with zero shaking.

3. Earthquake Trigger (Newmark Sliding Block)

Connect your Section 3 earthquake moment magnitude M_w and hypocentral distance r_hyp (m) to peak horizontal ground acceleration a_peak (m / s^2). Compute the critical acceleration a_c (m / s^2) needed to push FS down to 1.0:
a_c = std::max(0.0, (FS - 1.0) * g * std::sin(beta))
• Whenever ground shaking |a_h(t)| > a_c, the slope accelerates downslope and accumulates permanent Newmark displacement D_N (m):text
d2(D_N) / dt2 = std::max(0.0, std::fabs(a_h(t)) - a_c)
• Combined rain + quake hazard: Because a_c multiplies (FS - 1.0), a hillside already soaked by days of rain (FS ≈ 1.05) needs only a tiny tremor to release a massive landslide, whereas the same slope dry (FS ≈ 1.8) barely budges.
• Runout & radius invariance: Normalize H, h_w, D_N, and runout distance by R_p = std::max(model.radiusM(), 1.0) just like Sections 1–5, and deposit displaced regolith downslope at its wet angle of repose (lower than dry rubble when h_w / H is high, turning fast slides into mudflows/debris flows).
7. Soil liquefaction

Repeated earthquake shaking pumps excess pore-water pressure delta_u into loose, saturated sand or silt until the total pore pressure P_f approaches the confining normal stress sigma_n. Effective stress sigma_eff = sigma_n - P_f then falls toward zero and the ground briefly behaves like a heavy liquid. Liquefaction uses the same Mohr-Coulomb strength as Sections 1 and 6.

1. Where Liquefaction Can Happen (Eligibility Gate)

Excess pore pressure delta_u may build only when all three conditions hold:
- Saturation: perched water h_w covers the layer, or degree of saturation S_r >= 0.95. Dry sand settles and densifies instead.
- Loose granular sediment: low fines/clay content and low relative density D_r (typically 0.2 to 0.65, loose-to-medium sand or silty sand). Dense gravel drains too fast; cohesive clay resists rearrangement.
- Shallow overburden: the upper ~1 to 20 m, scaled proportionally by R_p = std::max(model.radiusM(), 1.0) for radius invariance, where confining stress is low enough for cyclic shaking to rearrange grains.

2. Cyclic Stress vs. Soil Resistance (Seed-Idriss Simplified Method)

Compare the shaking demand (cyclic stress ratio CSR) with the soil resistance (cyclic resistance ratio CRR), both dimensionless:

sigma_v  = rho_s * g * z                                  // total vertical stress at depth z (Pa)
sigma_v0 = std::max(sigma_v - P_f0, 1.0)                 // initial effective vertical stress (Pa)
r_d      = std::clamp(1.0 - 0.00765 * z_eq, 0.5, 1.0)    // depth stress-reduction factor
CSR      = 0.65 * (a_peak / std::max(g, 1e-4)) * (sigma_v / sigma_v0) * r_d
FS_liq   = CRR / std::max(CSR, 1e-6)                     // dimensionless

- z_eq = z * (R_earth / R_p) keeps the empirical depth-reduction curve radius-invariant across the s120 and s600 test planets.
- CRR scales with relative density D_r (about 0.08 for very loose sand to 0.35+ for dense sand) and is multiplied by a magnitude scaling factor MSF: greater than 1.0 for short M_w < 7.5 quakes with fewer cycles, less than 1.0 for long M_w > 7.5 quakes.
- FS_liq <= 1.0 means shaking is strong enough to trigger full liquefaction if enough cycles arrive.

3. Pore-Pressure Buildup and Drainage (r_u)

Track the dimensionless pore-pressure ratio r_u = delta_u / sigma_v0, clamped to [0, 1]:

dr_u / dt = r_gen * std::max(0.0, 1.0 / std::max(FS_liq, 1e-3) - 0.7) * shake_env
          - (c_v / std::max(H_drain * H_drain, 1e-4)) * r_u
r_u       = std::clamp(r_u, 0.0, 1.0)

- shake_env is 1.0 during active seismic wave arrival and 0.0 afterwards; r_gen (1/s) controls buildup per second of strong shaking; c_v (m^2/s, typically 1e-4 to 1e-2 for sand/silt) is the consolidation coefficient over drainage path H_drain (m).
- Feed total pore pressure P_f = P_f0 + r_u * sigma_v0 back into Section 1 and Section 6:

sigma_eff = std::max(0.0, sigma_n - P_f)                 // Pa
tau_res   = (1.0 - r_u) * C_eff + mu_s * sigma_eff        // Pa

- As r_u approaches 1.0, shear strength collapses toward a small residual value, letting even gentle 1 to 5 degree slopes slide sideways (lateral spreading).

4. Visible Surface Effects (Free and Fast to Render)

- Sand boils: where r_u >= 0.85 beneath a thin low-permeability cap layer, pressurized water and sand vent upward along cracks into small surface cones.
- Post-quake settlement: as r_u drains back toward 0.0 after shaking stops, surface elevation drops by volumetric strain eps_vol * H_layer (typically 0.5 % to 3 % of the liquefied layer thickness) and D_r rises slightly so the sand bed is denser next time.
- Sinking/tilting props: while r_u > 0.8, bearing capacity scales by (1.0 - r_u) so heavy structures sink or tilt into the softened layer until drainage finishes.
