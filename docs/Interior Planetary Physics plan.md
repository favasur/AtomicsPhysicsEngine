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

### 7. Verification

- Build and run only the headless sandbox tests through CMake.
- Keep all 1322 existing checks passing.
- Do not run or change the full engine build yet, because the engine is not wired to the interior model in this step.