Great job. Make sure all roads and bridges are physical, and bridge pillars should be made of concrete.

1. Store each placed pillar (or both columns of a portal gantry) as a simple vertical cylinder or oriented box record with (cx, cz, radius, yBottom, yTop).
2. In your custom rigid-body and player contact resolver in native/, test each body against pillars whose [yBottom, yTop] overlaps the body's vertical span.
3. When horizontal distance hypot(bx - cx, bz - cz) < bodyRadius + pillarRadius, push the body radially outward along (bx - cx, bz - cz) and cancel its inward velocity component (using the same impact impulse hook to trigger bogie derailment if a derailed train hits a pier).

Now we also need to add systems for tunnels, trains and railroads, inspired by the game Cities: Skylines. First train vehicle will be high-speed rail train Sapsan, so make sure the world supports travel at high speeds.

Share a unified CorridorKind (Road vs. Rail) across your existing RoadNode / RoadSegment graph, then add a third span state (SpanKind::Tunnel) beside Ground and Bridge so both car roads and railways automatically build estacades (viaducts) and hillside tunnels from the same (s, w) math. That keeps ROADV, ROADG, roadSurface(), and your multi-layer groundAt(u, v, bodyY) resolver working without duplicating spline or collision systems.

1. Parameterize RoadSegment for Both Roads and Railways

• Add CorridorKind (Road, Rail) to RoadSegment and RoadNode: Keep the same double-precision (east, north) cubic Bezier, t → s lookup table, and zero-roll flat cross-section (h(s) constant across [-W, +W]).
• Tighten rail geometry limits: Standard UK railway track uses 1.435 m gauge (with a typical single-track ballast half-width W ≈ 2.2 m–2.5 m or double-track W ≈ 4.2 m–4.6 m), much gentler longitudinal gradients (|dh/ds| <= 0.025–0.035, i.e., 2.5%–3.5%, vs. 0.10 for roads), and larger minimum curve radii so long carriages never clip each other on tight bends.
• Keep road and rail graphs separate at nodes unless explicitly crossed: Reject automatic merging between Road and Rail nodes unless the player builds a level crossing (CrossingNode), where both share h_node and road.frag draws timber/rubber flangeway panels plus warning stripes instead of standard road crosswalks.
• Render track beds in road.frag: When CorridorKind::Rail is active, shade crushed ballast across [-W, +W], transverse sleepers at fixed arc-length spacing (~0.65 m), and raised steel rail heads at w_track ± 0.7175 m using the same short tangent-space parallax raymarch and bevel normals you use for thermoplastic road markings.

2. Automatic Estacades (Viaducts) and Hillside Tunnels

1. Classify every arc-length sample s on both Road and Rail segments into SpanKind::Ground, SpanKind::Bridge (estacade), or SpanKind::Tunnel using clearance Δh = h(s) - H_terrain(Q) and pairwise crossing checks against other corridors:
	• Estacade (SpanKind::Bridge): Trigger when Δh >= 6.0 m (or manually toggled elevated), when crossing water, or when passing >= 5.3 m above another road or railway (use >= 6.0 m headroom above electrified rail tracks for overhead line equipment).
	• Tunnel (SpanKind::Tunnel): Trigger when overburden exceeds portal depth (H_terrain(Q) - h(s) >= 6.0 m for roads or >= 6.5 m for double-track rail), with a short hysteresis band (such as 1.5 m) so undulating hillsides do not flicker rapidly between cut and tunnel.
	• Cut-and-fill (SpanKind::Ground): Keep your 1.5:1 smoothstep blend (E = 1.5 * |h(s) - H_terrain|) between the two thresholds so shallow rises form open cuttings and low fills form earth embankments.
2. Skip terrain height modification inside both SpanKind::Bridge and SpanKind::Tunnel in roadSurface() and CPU H_final—leaving valleys open beneath estacades and leaving the natural hill intact above tunnels.
3. Cut clean openings only at tunnel portals (where a segment transitions between Ground and Tunnel): stamp a portal cutout mask around the arch mouth (u, v, w, h(s)) so the terrain mesh opens around the headwall without carving a trench across the whole hill.
4. Extrude closed shell geometry in ROADV: for Bridge spans emit deck slab, parapets/acoustic barriers, and piers (using your portal-gantry rule when straddling a lower road or track); for Tunnel spans emit an inward-facing vaulted concrete/brick bore above h(s) with ceiling height matching clearance (5.3 m+ road, 6.0 m+ rail).
5. Update groundAt(u, v, bodyY) and ceiling checks so bodies inside a Tunnel span stay supported on h(s) (ignoring the hill surface overhead until exiting the portal) and collide with the vault ceiling and side walls at |w| = W.

3. Train Movement Along (s, w_track)

• Follow arc length s directly (no free lateral drift): Track each bogie by (segmentId, trackIndex, s, direction) rather than 4 free raycast wheels; advance s += speed * dt and transition cleanly across connected Rail edges at each RoadNode using stored turn-link tables.
• Two-bogie rigid carriage placement: For a carriage of bogie spacing B (for example 14 m–18 m), evaluate world positions P_front at s + B/2 and P_rear at s - B/2 (walking into adjacent connected segments when crossing a node), place the car body at their midpoint, and orient its forward axis along normalize(P_front - P_rear) with zero sideways roll so coaches articulate realistically over curves, estacades, and tunnel grades.
• Coupled consist spacing: Chain locomotive and coaches along cumulative arc length s_k = s_0 - k * (carLength + couplerGap) and apply gravity along the track tangent (-g * dh/ds) so heavy trains slow down climbing 2.5% ramps and accelerate descending them.

Give every bogie and carriage a two-state motion model (OnTrack vs. Derailed) backed by your existing custom rigid-body solver in native/, so normal running rides the exact (segmentId, trackIndex, s) spline while lateral flange overload, missing track, or blast impulses detach individual bogies and snap couplers into free 3D rigid bodies. That keeps trains smooth and jitter-free at speed without sacrificing full sandbox destruction when a train hits a boulder, blast wave, or broken estacade.

1. Flange-Constraint Forces and Derailment Triggers

• Compute lateral flange demand while OnTrack: From the track's signed horizontal curvature \(\kappa(s)\) (approximated from your flattened polyline heading change \(\Delta\psi / \Delta s\)) and forward speed \(v\), evaluate required centripetal acceleration \(a_{\text{lat}} = v^2 \vert\kappa(s)\vert\) and total lateral load \(F_{\text{lat}} = m_{\text{bogie}}\,a_{\text{lat}} + F_{\text{impact,lat}}\).
• Use a real flange-climb criterion (Nadal ratio): Compare lateral flange force \(L\) against instantaneous vertical wheel load \(V\) (reduced on crests where \(v^2 (d^2h/ds^2)\) unloads the wheels, or during blasts/earthquakes). Trigger flange climb when \(L / V > \mu_{\text{climb}}\) (roughly 0.8–1.2, tuned for gameplay feel) or when an external impulse exceeds the flange yield threshold.
• Check structural track continuity: Also detach immediately if the segment ahead ends at an open buffer stop, enters a damaged/cut Bridge span, or collides with a rigid body sitting inside the loading gauge (|w - w_track| <= 1.6 m, height <= 4.2 m above rail head).

2. Two-Stage Detachment (Bogies, Car Body, and Couplers)

1. Split each vehicle into three linked pieces: frontBogie, rearBogie, and carBody (connected by ball-and-socket pivot pins spaced B apart, typically 14 m–18 m), plus breakable Coupler links between adjacent cars in the consist.
2. Allow per-bogie state transitions (OnTrack → Derailed) so a front bogie can jump the rails and plough through ballast while the rear bogie briefly stays guided along the steel rails—producing realistic jackknifing and accordion pileups instead of flipping the entire train as one stiff block.
3. On the frame a bogie transitions from OnTrack to Derailed, seed its free rigid body with the exact world position, orientation, linear velocity v * tangent(s), and angular velocity v * kappa(s) * up, plus the lateral kick impulse that caused the derailment.
4. Break a Coupler whenever tension or compression exceeds its drawgear limit (or when twist angle between coupled cars exceeds ~35°–45°), letting trailing cars either keep rolling under emergency brake drag or pile into the derailed lead car.
5. Apply anisotropic ground friction once Derailed: high sideways ploughing resistance on ballast/soil (H_final) so derailed wheels dig trenches and kick up gravel, paired with lower longitudinal sliding friction so heavy steel cars carry convincing momentum.

3. Realistic Weight, Braking, and Contact Behavior

• Realistic mass and deceleration: Model a locomotive around 80 t–120 t and passenger coaches around 35 t–50 t with low rolling resistance on steel (~0.002–0.004), wheel-rail adhesion capped around μ ≈ 0.25–0.35 (lower when your weather system wets the rails with rain or snow), and propagation delay along the consist so rear coaches bunch briefly against couplers during emergency braking.
• Reuse your multi-layer groundAt(u, v, bodyY) and vault colliders: Once Derailed, query groundAt(u, v, bodyY) so carriages tumbling off an estacade fall cleanly onto the valley or lower road below rather than floating at bridge height, and bounce inside SpanKind::Tunnel side walls and vault ceilings instead of clipping through hillsides.
• Keep ROADV rails intact (or scar them): Leave the track spline in place so players can inspect the derailment site or spawn another train after clearing wreckage, and optionally pass recent flange-scrape offsets (s, w) into your ballast shader to darken ploughed gravel beside the sleepers.