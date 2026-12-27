I will inspect the sandbox world adapter, geology interface, and body naming so the plan matches the existing code. I will not edit files yet.

## Plan: headless planetary interior model

No files have been changed. I will wait for your approval before editing.

### 1. New files and public API

Add only:

- `native/sandbox/interior.h`
- `native/sandbox/interior.cpp`
- Add `interior.cpp` to `native/sandbox/CMakeLists.txt`
- Add tests to `native/sandbox/tests/sandbox_tests.cpp`

Do not change engine shaders, `native/build.bat`, or `saves/planet_7_5f3759df.bin` in this step.

Proposed API in `namespace sandbox`:

- `enum class BodyPreset { MainPlanet, Moon, Rime, Ember }`
- `enum class InteriorMode { Physical, EarthAnalogue }`
- `enum class InteriorLayer { Crust, UpperMantle, LowerMantle, OuterCore, InnerCore }`
- `enum class InteriorPhase { Solid, PartialMelt, Liquid }`
- `struct InteriorSample`:
  - `InteriorLayer layer`
  - `double densityKgM3`
  - `double pressurePa`
  - `double gravityMps2`
  - `double temperatureK`
  - `double meltFraction`
  - `InteriorPhase phase`
  - crust geology fields: `RockType rock`, `OreType ore`, `double oreRichness`
  - `double radiusM`, `double normalizedRadius`
- `class PlanetaryInterior`:
  - constructor takes `const WorldAdapter& world` and `InteriorMode`
  - reads `world.radius()` and `world.body()` once at init. Presets use only normalized fractions, not literal radii.
  - precomputes the 1D profile at construction.
  - `InteriorSample sampleInterior(const D3& n, double depth) const`
  - read-only profile accessors for tests: shell count, shell boundaries, `centerGravity()`, `earthAnalogueScale()`.

### 2. Body presets and shell layout

Define presets by normalized radius fraction `x = r / R`:

- MainPlanet: Earth-like crust, upper mantle, lower mantle, liquid outer core, solid inner core.
- Moon: thick crust, smaller mantle and core.
- Rime: thick cold outer shell and smaller core.
- Ember: thin crust and hotter mantle/core.

Each preset stores:

- shell boundaries as `x` fractions
- reference density `rho0`
- bulk modulus `K0`
- thermal expansion `alpha`
- reference temperature `T0`
- surface temperature
- adiabatic and melting-curve constants

`world.body()` selects the default preset: `0 = MainPlanet`, `1 = Moon`, `2 = Rime`, `3 = Ember`. An explicit preset constructor overload can be added for tests.

### 3. Hydrostatic profile

Use 384 radial shells. Store values in double precision.

At init, run 5 passes:

1. Start from reference densities.
2. Compute shell volumes from `R` read from `WorldAdapter`.
3. Integrate enclosed mass outward from the centre.
4. Compute gravity:
   - `g(0) = 0` exactly.
   - `g(r) = G * M(r) / r²` for `r > 0`.
5. Integrate pressure inward from surface pressure `P(R) = 0`:
   - `dP/dr = -rho * g`.
6. Update density:
   - `rho = rho0 * (1 + P / K0 - alpha * (T - T0))`
   - clamp to a positive minimum and recompute mass for the next pass.

Modes:

- `Physical`: use real rock and iron densities with normal `G`.
- `EarthAnalogue`: use the same solver, then scale gravity and pressure by `6371000.0 / R`. This makes normalized profiles of the 600 km and 120 km bodies comparable while still reading the real radius from the world.

Sampling uses binary search and linear interpolation between shells. No hydrostatic solve happens per query.

### 4. Temperature, plumes and phase

Temperature model:

- Conductive gradient through the crust.
- Adiabatic gradient through convecting upper mantle, lower mantle and outer core.
- Thermal boundary-layer jumps at:
  - crust base (Moho)
  - core-mantle boundary
- Smaller conductive gradient in the solid inner core.
- Surface temperature comes from the preset.

Plume anomaly:

- Deterministic low-order spherical function built from fixed unit axes and dot products with normalized `D3 n`.
- Depends only on direction `n`, not on radius or planet-space metres.
- Add a small positive or negative temperature anomaly, strongest in the mantle and weaker in the core.
- Normalize the input direction so `n` and `2*n` give the same result.

Melting and phase:

- Use a pressure-dependent melting curve `T_melt(P)` with separate rock and iron parameters.
- Use a solidus/liquidus band around the curve.
- Return:
  - `meltFraction = 0` and `Solid` below solidus.
  - `PartialMelt` with `0 < meltFraction < 1` between solidus and liquidus.
  - `meltFraction = 1` and `Liquid` above liquidus.
- Tune MainPlanet so the outer core is liquid and the inner core is solid.

### 5. Crust handoff to geology

For depth inside the crust shell (`x >= crustBaseFraction`):

- Call `geology::strataAt(world, n, depth)` and `geology::sampleAt(world, n, depth)`.
- Return their rock, ore and richness in `InteriorSample`.
- Take pressure, gravity, density and temperature from the precomputed radial profile, blended with the crust preset.
- At the crust base, keep density and temperature continuous within tolerance so the shallow geology query and deep interior query join without a visible jump.

### 6. Tests to add

Add focused tests and register them in `main()`:

1. **Hydrostatic pressure and gravity**
   - Surface pressure is near zero.
   - Pressure increases monotonically with depth toward `r = 0`.
   - `centerGravity() == 0` and sampled gravity approaches zero at the centre.
   - Density and pressure remain finite and positive.

2. **Crust continuity with geology**
   - Sample points inside the crust and compare rock, ore and richness with `geology::strataAt` and `sampleAt`.
   - Check density and temperature around the crust base have no large jump.

3. **Phase state on MainPlanet**
   - Sample outer core: `Liquid`, melt fraction near `1`.
   - Sample inner core: `Solid`, melt fraction near `0`.
   - Check at least one mantle region is solid or partially melted.

4. **Radius and angular invariance**
   - Use `RadiusWorld` with `120000` m and `600000` m.
   - In `EarthAnalogue` mode, compare the same normalized radius `x` and direction `n`: layer, density, pressure, gravity, temperature, melt fraction and phase match within tolerance.
   - Check the plume anomaly uses only direction: same `n` at both radii gives the same anomaly.
   - Check `n` and a scaled version of `n` give the same sample.

5. **Preset and adapter checks**
   - Construct models for all four presets.
   - Verify `world.radius()` changes shell positions without changing preset fractions.
   - Verify `Physical` and `EarthAnalogue` modes differ in pressure/gravity scale as expected.

### 7. Realistic faults, subduction and earthquakes

To make faults, subduction, and earthquakes feel realistic without running a full finite-element mantle simulation, couple a thin-shell plate boundary model with Coulomb failure stress, thermal slab buoyancy, and a stick-slip earthquake cycle (Burridge–Knopoff or rate-and-state friction). Since your engine already queries planetary interiors by normalized depth (x), these equations plug straight into your existing radial pressure, gravity, and temperature profiles.

1. Faults & Brittle Failure (Mohr–Coulomb)

Rock breaks when shear stress \(\tau \) along a fault plane beats the clamping friction created by effective normal stress:
\(\tau _{\text{crit}}=C+\mu _{s}(\sigma _{n}-P_{f})\)
• Variables: \(C\) is rock cohesion, \(\mu _{s}\) is static friction (typically 0.6–0.85 for dry rock, per Byerlee's law), \(\sigma _{n}\) is compressive normal stress across the fault, and \(P_{f}\) is pore-fluid pressure (which pushes the walls apart and weakens the fault).
• Anderson's fault types: Comparing the three principal stresses (\(\sigma_1 \ge \sigma_2 \ge \sigma_3\)) automatically picks the fault style and dip angle \(\theta = \frac{1}{2}\tan^{-1}(1/\mu_s)\) (roughly \(30^{\circ }\) from \(\sigma _{1}\)):
	• Normal fault (extensional): \(\sigma _{1}\) is vertical; crust pulls apart and dips steeply (\(\approx 60^{\circ }\) from horizontal).
	• Thrust / reverse fault (compressional): \(\sigma _{3}\) is vertical; crust squeezes together and dips shallowly (\(\approx 30^{\circ }\)).
	• Strike-slip fault (transform): \(\sigma _{2}\) is vertical; plates slide sideways along a near-vertical plane (\(\approx 90^{\circ }\)).
• Brittle-to-ductile cutoff: At depth, heat lets rock flow instead of snapping. Take \(\tau_{\max}(z) = \min(\tau_{\text{crit}}(z), \tau_{\text{ductile}}(T, \dot{\varepsilon}))\) using your existing temperature lookup \(T(z)\) so earthquakes naturally shut off below the brittle-ductile transition (around \(300\text{–}450^\circ\text{C}\) in continental crust).

2. Subduction Mechanics (Slab Pull vs. Bending)

Subduction runs on negative buoyancy: cold oceanic lithosphere is denser than the hot asthenosphere beneath it.
• Thermal age & thickness: As oceanic crust moves away from a ridge for age \(t\), it cools and thickens by half-space cooling: \(h(t) \approx 2.32 \sqrt{\kappa t}\) (with thermal diffusivity \(\kappa \approx 10^{-6}\text{ m}^2/\text{s}\)). Young crust stays buoyant and resists sinking; old crust gets heavy and sinks readily.
• Slab pull force (per unit trench length):
\(F_{\text{sp}}=\Delta \rho \,g\,h\,L\sin \delta \)
Here \(\Delta \rho \approx \rho_m \alpha \Delta T\) comes from thermal expansion \(\alpha \) times the slab-to-mantle temperature contrast \(\Delta T\) from your interior model, \(g\) is local gravity, \(L\) is subducted slab length, and \(\delta \) is dip angle.
• Resisting forces: Balance \(F_{\text{sp}}\) against bending resistance at the trench (\(F_b \propto E h^3 / R_b^3\), where \(R_{b}\) is bend radius) and mantle viscous drag (\(F_d \propto \eta v_{\text{sink}}\)). Setting \(F_{\text{sp}} = F_b + F_d\) gives a stable sinking speed \(v_{\text{sink}}\) without needing a 3D fluid solver.
• Wadati–Benioff quakes: Keep tracking slab temperature as it descends. Even when surrounding mantle is ductile, the cold core of the slab stays brittle down to \(\sim 660\text{ km}\) (scaled by your planet's radius and gravity), giving you deep-focus earthquakes along the dipping plane.

3. Earthquakes & Slip Scaling

Give each fault patch a stored slip deficit \(u\) that grows at relative plate velocity \(v_{\text{pl}}\): \(\dot{u} = v_{\text{pl}} - v_{\text{slip}}\).
• Triggering (simple vs. realistic):
	• Fast stick-slip (Burridge–Knopoff): Shear stress rises as \(\tau = k u\) (effective spring stiffness \(k\)). When \(\tau \ge \tau_{\text{crit}}\), drop friction to dynamic \(\mu_d < \mu_s\), slip until \(\tau \) falls to the arrest stress \(\tau _{\text{arr}}\), and transfer a fraction of the dropped stress to neighboring fault patches (this automatically produces foreshock/aftershock cascades).
	• Smooth nucleation (rate-and-state friction): If you want slow slip and realistic aftershock decay (Omori's law), replace fixed \(\mu \) with \(\mu(V, \theta) = \mu_0 + a \ln(V / V_0) + b \ln(V_0 \theta / D_c)\), where \(V\) is slip speed, \(\theta \) is contact state age, and \(D_{c}\) is critical slip distance. Patches with \(a - b < 0\) snap into earthquakes; patches with \(a - b > 0\) creep quietly.
• Seismic moment & magnitude: Once a connected cluster of patches ruptures with area \(A\) and mean slip \(\={D}\), compute moment and moment magnitude directly:
\(M_{0}=G\,A\,\={D},\qquad M_{w}=\frac{2}{3}\log _{10}(M_{0})-6.07\)
where \(G\) is shear modulus (around \(30\text{ GPa}\) for crust) and \(M_{0}\) is in \(\text{N}\cdot\text{m}\).

Keeping It Radius-Invariant

Because your test suite checks scaling invariance (s120 vs s600), normalize fault patch lengths, slab depth \(L\), and slip deficit by model.radiusM(), and feed local \(g\) and \(T(x)\) from sampleInterior(...) instead of hard-coded Earth kilometers. That way changing planetary radius preserves dimensionless stress ratios and rupture statistics automatically.
If you'd like, I can:
Write a compact C++ header sketch matching your sampleInterior APIDerive the dimensionless scaling groups so s120 vs s600 invariance tests pass out of the box


### 8. Realistic volcanoes

To make volcanoes feel realistic on top of the plate and interior model you already have, drive magma generation with a pressure- and water-shifted solidus, rise it through buoyancy-driven magma chambers, and let volatile gas content plus silica viscosity decide whether an eruption oozes or explodes. Because your sampleInterior(...) call already returns temperatureK, pressurePa, and meltFraction, you can feed those straight into the surface volcano state.

1. Where Magma Forms (Three Melting Triggers)

Mantle rock is mostly solid until local temperature \(T\) crosses its solidus \(T_{\text{sol}}(P, w)\) (where \(P\) is pressure and \(w\) is water mass fraction):
\(T_{\text{sol}}(P,w)\approx T_{0}+\alpha _{P}P-\beta _{P}P^{2}-\gamma _{w}w^{0.75}\)
• Decompression melting (divergent ridges & hotspots): Hot rock rises fast enough that it keeps most of its heat while \(P\) drops, pushing \(T > T_{\text{sol}}(P, 0)\). This produces low-water, fluid basaltic melt (shield volcanoes and rift fissures).
• Flux melting (subduction zones): Your sinking slab carries trapped water down into the hot mantle wedge above it. Raising \(w\) drops \(T_{\text{sol}}\) sharply through the \(-\gamma _{w}w^{0.75}\) term, melting the wedge without extra heat and creating wet, gas-rich andesitic to rhyolitic magma (steep stratovolcanoes).
• Melt fraction update: Where \(T > T_{\text{sol}}\), map excess temperature against the liquidus \(T_{\text{liq}}(P, w)\) as \(\phi = \text{clamp}\!\left(\frac{T - T_{\text{sol}}}{T_{\text{liq}} - T_{\text{sol}}},\, 0,\, 1\right)\). Once \(\phi \) passes a percolation threshold (\(\approx 0.01\text{–}0.03\)), melt drains upward into crustal storage.

2. Magma Ascent & Chamber Overpressure

Melt rises because liquid magma is less dense than surrounding rock (\(\Delta \rho = \rho_{\text{rock}} - \rho_{\text{magma}} > 0\)). Feed each volcanic vent with a shallow magma chamber of volume \(V\) and elastic wall compressibility \(\beta _{c}\):
\(\frac{d(\Delta P)}{dt}=\frac{Q_{\text{in}}-Q_{\text{out}}}{\beta _{c}V}\)
• Buoyancy head: Supply rate \(Q_{\text{in}}\) scales with \(\Delta \rho \, g \, k / \eta_m\), using your local gravity \(g\), rock permeability \(k\), and magma viscosity \(\eta _{m}\).
• Eruption trigger & arrest: A dike cracks open to the surface when chamber overpressure \(\Delta P\) beats local crustal tensile strength \(T_{s}\) (roughly \(1\text{–}10\text{ MPa}\)). Flow continues at rate \(Q_{\text{out}} \propto \Delta P / \eta_m\) until \(\Delta P\) drops back below a closure threshold \(\Delta P_{\text{close}}\).
• Caldera collapse: If a huge eruption drains \(\Delta P\) far enough negative that the roof loses support, drop the vent elevation into a circular basin and reset the chamber ceiling.

3. Viscosity, Gas Exsolution & Eruption Style

Two numbers—silica fraction \(x_{\text{SiO}_{2}}\) (around 0.48 for basalt up to 0.72 for rhyolite) and dissolved water/gas \(w\)—separate gentle lava flows from explosive blasts:
• Viscosity (Arrhenius scaling): Silica chains tangle together and skyrocket viscosity as melt cools:
\(\eta _{m}(T,x_{\text{SiO}_{2}},w)=\eta _{0}\exp \!\left(\frac{E_{a}(x_{\text{SiO}_{2}},w)}{RT}\right)\)
Basalt flows easily (\(\sim 10^1\text{–}10^3\text{ Pa}\cdot\text{s}\)), letting gas bubbles escape calmly. Rhyolite is sticky (\(\sim 10^6\text{–}10^9\text{ Pa}\cdot\text{s}\)), trapping expanding gas.
• Gas solubility (Henry's law): As magma rises and pressure \(P\) falls, maximum dissolved gas drops as \(w_{\text{sat}}(P) \approx s \sqrt{P}\). Any excess \(w - w_{\text{sat}}(P)\) flashes into bubbles.
• Fragmentation switch: Track gas volume fraction \(\alpha _{g}\) in the upper conduit. Below \(\alpha_g \approx 0.70\text{–}0.75\), magma erupts effusively as lava flows that spread far and build broad shields. Above that threshold, bubbles merge and rip the magma apart into an explosive ash column, pyroclastic density currents, and a steep cone.

4. Landform Shape & Radius Scaling

• Slope from viscosity: Deposit erupted volume along the heightfield using a viscosity-linked angle of repose—low slopes (\(3^\circ\text{–}10^\circ\)) for runny basalt shields, steep flanks (\(25^\circ\text{–}35^\circ\)) for alternating layers of viscous lava and ash.
• Radius-invariant tests: Just like your fault checks (s120 vs s600), normalize conduit depth, chamber radius, and runout distance by model.radiusM(), and express solidus pressure \(P\) in dimensionless lithostatic units \(P / (\rho_0 g R)\) so eruption styles stay consistent when planet size changes.
If you'd like, I can:
Sketch a compact C++ struct and step function that hooks magma chambers into your sampleInterior outputOutline how to couple earthquake swarms to rising chamber overpressure \(\Delta P\) before an eruption


### 9. Realistic volcano gas rings

Volcanic vortex rings—those eerie white halos blown by volcanoes like Mount Etna and Stromboli—are genuinely gorgeous, and they are surprisingly cheap to simulate realistically because you only need a 1D vortex-ring state (position, major radius, core radius, circulation, and water-vapor mass) rather than a 3D CFD grid.

1. When a Vent Puffs a Ring (Formation Number)

A ring only forms when a near-circular vent fires a short, clean gas pulse (for example, a large gas slug bursting in low-viscosity basaltic magma, where \(\alpha _{g}\) spikes briefly without shattering the conduit into an ash blast).
• Slug length-to-diameter ratio: Track the slug length \(L_{s}\) ejected at speed \(U_{0}\) over pulse duration \(\Delta t\) (\(L_s \approx U_0 \Delta t\)) out of a vent of diameter \(D = 2 R_v\).
• Universal pinch-off: Lab vortex-ring experiments (Gharib, Rambod & Shariff) show a clean ring pinches off around a formation number of \(L_s / D \approx 3.6\text{–}4.5\). If \(L_s / D\) is much smaller than 1, it dissipates right away; if it is much larger than 4.5, the extra gas trails behind as an ordinary buoyant plume.
• Initial circulation \(\Gamma \): Using the slug model for a pulsed jet:
\(\Gamma \approx \frac{1}{2}U_{0}^{2}\Delta t=\frac{1}{2}U_{0}L_{s}\)
Set initial major ring radius \(R_0 \approx R_v\) (or slightly wider, \(\sim 1.1\text{–}1.2\,R_v\), as the shear layer rolls up) and core radius \(a_0 \approx 0.15\text{–}0.25\,R_0\).

2. Self-Propulsion, Buoyancy & Entrainment

A thin vortex ring climbs on its own vorticity (Kelvin–Saffman formula), boosted by warm steam buoyancy and slowed as it drags in outside air:
\(U_{\text{ring}}=\frac{\Gamma }{4\pi R}\left[\ln \!\left(\frac{8R}{a}\right)-\frac{1}{4}\right]\)
• Entrainment growth: As the ring rises a distance \(s\), it folds ambient air into its core so its radius widens linearly: \(R(s) = R_0 + \alpha_e s\), with entrainment coefficient \(\alpha_e \approx 0.01\text{–}0.03\) for clean vortex rings (much tighter than a turbulent jet, which is why rings stay crisp for hundreds of meters).
• Impulse conservation: Track vertical hydrodynamic impulse \(I \approx \pi \rho_{\text{amb}} \Gamma R^2\). Buoyancy from warm steam adds impulse each step:
\(\frac{dI}{dt}=(\rho _{\text{amb}}-\rho _{\text{ring}})\,g\,V_{\text{ring}}\)
where torus volume is \(V_{\text{ring}} = 2\pi^2 R a^2\). Solve back for \(\Gamma = I / (\pi \rho_{\text{amb}} R^2)\) so widening \(R\) naturally slows the ring down while warm steam keeps pushing it upward.
• Crosswind drift & breakdown: Advect the ring center by local wind \(\mathbf{v}_{\text{wind}}(z)\), tilt its axis slightly with wind shear \(\partial \mathbf{v}_{\text{wind}} / \partial z\), and dissolve it once turbulent core waves grow (when core slenderness \(a / R\) passes \(\sim 0.45\) or circulation drops below a noise floor).

3. Why It Turns White (Steam Condensation)

The ring itself is mostly invisible water vapor and volcanic gas until adiabatic cooling chills it below the local dew point:
• Mix ring temperature \(T_{r}\) and vapor mass fraction \(q_{r}\) with ambient air (\(T_{\text{amb}}(z), q_{\text{amb}}(z)\)) as \(V_{\text{ring}}\) grows.
• Compute saturation vapor pressure \(e_s(T_r)\) with Magnus–Tetens:
\(e_{s}(T_{r})=610.94\exp \!\left(\frac{17.625\,(T_{r}-273.15)}{T_{r}-30.11}\right)\text{\ Pa}\)
• Condensed liquid cloud fraction is simply \(\max(0, q_r - q_{\text{sat}}(T_r, P_{\text{amb}}))\). That gives you a ring that starts nearly transparent right above the crater rim, snaps into a bright white halo as it cools, and gently fades back to clear air as dry ambient air mixes in.

4. Radius-Invariant Scaling

Normalize \(R\), \(a\), vent radius \(R_{v}\), and climb distance \(s\) by model.radiusM(), and scale gravity \(g\) and ambient pressure \(P_{\text{amb}}\) from your planet's surface profile so vortex rings stay proportional across your s120 and s600 test planets.
If you'd like, I can write a compact C++ VortexRing struct and step function that plugs straight into your volcano eruption pulse and renders cleanly as a torus particle.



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

#### 4. Volcanoes & Magma Systems

##### #4.1 Solidus & Three Melting Triggers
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

##### 4.2 Magma Ascent, Chamber Overpressure & Caldera Collapse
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

##### 4.3 Viscosity, Gas Exsolution & Eruption Style
Use code with caution.
Track silica mass fraction x_SiO2 (range 0.48 for basalt up to 0.72 for rhyolite) and dissolved water/volatile mass fraction w (1):
• Arrhenius viscosity (Pa * s):text
eta_m(T, x_SiO2, w) = eta_0 * std::exp(E_a(x_SiO2, w) / std::max(R_gas * T, 1.0))
Use code with caution.

	• R_gas = 8.314462618 J / (mol * K) (universal gas constant).
	• Target viscosity orders of magnitude:
		• Basalt (x_SiO2 ~ 0.48): 1e1 to 1e3 Pa * s (bubbles escape calmly).
		• Rhyolite (x_SiO2 ~ 0.72): 1e6 to 1e9 Pa * s (traps expanding gas).
• Henry's-law volatile solubility:text
w_sat(P) = s_sol * std::sqrt(std::max(P, 0.0))
w_exsol  = std::max(0.0, w - w_sat(P))
Use code with caution.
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
text
D   = std::max(2.0 * R_v, 1e-4)
L_s = U_0 * delta_t                  // slug length (m) for jet speed U_0 (m/s) and duration delta_t (s)
FN  = L_s / D                        // formation number (dimensionless)
Use code with caution.
• Formation-number gate (Gharib, Rambod & Shariff):
	• Clean pinch-off occurs at FN around 3.6 to 4.5.
	• If FN << 1.0, the puff dissipates immediately without forming a ring.
	• If FN > 4.5, cap the ring's slug at L_s_ring = FN_max * D (FN_max in [3.6, 4.5]) and send any remaining gas into a standard buoyant plume.
• Initial ring state:text
Gamma_0 = 0.5 * U_0 * U_0 * delta_t      // equivalently 0.5 * U_0 * L_s_ring (m^2 / s)
R_0     = c_R * R_v                      // c_R in [1.0, 1.2] (m)
a_0     = c_a * R_0                      // c_a in [0.15, 0.25] (m)
I_0     = pi * rho_amb * Gamma_0 * R_0 * R_0
Use code with caution.

5.2 Self-Propulsion, Entrainment, Buoyancy & Breakdown

At each step dt (s):
1. Kelvin–Saffman self-induced climb speed (m / s):text
ratio  = std::max(8.0 * R / std::max(a, 1e-6), 1.3)   // keeps ln(8R/a) - 0.25 > 0
U_ring = (Gamma / (4.0 * pi * std::max(R, 1e-6))) * (std::log(ratio) - 0.25)
Use code with caution.
2. Linear radius entrainment: As climb path length s (m) increases by ds = std::max(U_ring, 0.0) * dt:text
R = R_0 + alpha_e * s
Use code with caution.
with entrainment coefficient alpha_e in [0.01, 0.03] (dimensionless).
3. Torus volume & buoyant impulse update:text
V_ring = 2.0 * pi * pi * R * a * a                    // m^3
dI_dt  = (rho_amb - rho_ring) * g * V_ring            // kg * m^2 / s^2
I      = std::max(0.0, I + dI_dt * dt)
Gamma  = I / std::max(pi * rho_amb * R * R, 1e-9)     // m^2 / s
Use code with caution.
4. Wind drift, shear tilt & dissipation:
	• Advect ring center by local wind velocity v_wind(z) (m / s) plus vertical U_ring.
	• Tilt ring axis proportionally to vertical wind shear d(v_wind) / dz (1 / s).
	• Despawn/dissolve the ring once core slenderness a / std::max(R, 1e-6) >= 0.45 or std::fabs(Gamma) < Gamma_min.

5.3 Steam Condensation (Visible White Halo)

Mix ring temperature T_r (K) and water-vapor mass fraction q_r ([0.0, 1.0]) with ambient air (T_amb(z) in K, q_amb(z) in [0.0, 1.0]) proportionally to newly entrained volume as V_ring grows.
Compute saturation vapor pressure e_s(T_r) (Pa) using Magnus–Tetens (T_r must be in Kelvin, clamped above 31.0 K to avoid division by zero):
text
T_safe = std::max(T_r, 31.0)
e_s    = 610.94 * std::exp((17.625 * (T_safe - 273.15)) / (T_safe - 30.11))   // Pa
Use code with caution.
Convert e_s to saturation specific humidity q_sat(T_r, P_amb) using ambient pressure P_amb (Pa) and molar mass ratio eps = M_w / M_air (~0.622 for Earth-like air, parameterized by planet atmosphere):
text
e_clamped = std::min(e_s, 0.99 * std::max(P_amb, 1.0))
q_sat     = (eps * e_clamped) / std::max(P_amb - (1.0 - eps) * e_clamped, 1e-6)
q_cond    = std::max(0.0, q_r - q_sat)    // condensed liquid cloud fraction driving opacity
Use code with caution.
This produces a ring that exits nearly transparent above the crater rim, flashes bright white as it cools below dew point, and fades smoothly back into clear air as dry ambient air mixes in.
