Structure Homesteading as a continuous physical site-engineering loop built around four coupled fields—terrain grade, ground moisture, thermal enclosure, and soil health—rather than a build menu of snapping prefabs. That keeps it completely consistent with your non-voxel clay system: every shelter, hearth, cellar, and crop plot lives directly on the continuous world and earns its benefits from real geometry and material properties.

1. Break Homesteading Into Four Build Phases

Build one vertical slice at a time so each layer immediately unlocks a real survival payoff:
1. Site prep & drainage: Let the player scrape topsoil, level a continuous heightfield pad ground_y(x, z), and cut shallow perimeter ditches so rainwater flows away from where they sleep and fire clay.
2. Enclosure & hearth: Build walls from continuous members (driven posts, woven wattle panels, daubed clay plaster using your existing moisture/temper_fraction data, stacked stone, or turf) and compute shelter quality straight from roof coverage, wall gap area, and hearth radiation.
3. Storage & food preservation: Use the exact vessels and cellars the player already made—sealed crocks, underground root pits where soil depth damps day/night temperature swings, and drying racks near hearth heat.
4. Cultivation & animals: Track continuous soil patches (moisture, organic_matter, compaction, sun_exposure) instead of farm tiles, where hoeing loosens compaction, ditches feed water, and clay pots/canals carry irrigation.

2. Core Data Architecture (native/sandbox/homestead.h)

Keep the world representation lightweight by storing continuous patches and structural spans rather than a dense grid of building pieces:
• Site heightfield & hydrology patch: Local high-resolution patch (ground_y, topsoil_depth, soil_moisture, compaction) layered over the base terrain whenever a player digs, levels, or treads repeatedly (forming worn footpaths automatically).
• Structural members (posts, beams, wattle spans, stone courses): Line segments and swept ribbons defined by endpoints, thickness, material properties (thermal conductivity, rot resistance, fire resistance), and daub coating coverage (0..1).
• Enclosure probe: Periodically cast a small bundle of rays (32–64 hemisphere directions) from any interior point (bed, hearth, storage crock, kiln) to measure sky exposure, wind leak fraction, and rain shadow without needing room-detection graphs.
• Microclimate state: Derive local air temperature, draft speed, and humidity at any point from ambient weather blended by enclosure fraction, hearth distance (1 / r^2 plus smoke venting check), and burial depth below ground_y.

3. Keep Every Mechanic Physical & Low-Chore

• Tie clay directly into building: Daubing wet clay onto woven hazel/willow wattle uses the same clay_fraction, grit_fraction, and temper_fraction values from your pottery system—tempered daub resists rain erosion and hairline cracking, while untempered mud washes out in storms.
• Make smoke ventilation emerge from geometry: If a hearth sits under high sky occlusion with no roof opening above it, smoke pools inside the enclosure; leaving a ridge gap or building a clay-lined hood lets hot air escape while keeping rain off the coals.
• Reward real siting decisions: Building in a low hollow floods the floor during rain; building on a gentle south-facing slope above the water table stays dry, catches winter sun, and puts clay banks and creek water within walking distance.
• Reuse one interaction grammar: Keep the same physical hands-on controls you established for molding—place/drive stakes or lay courses with LMB, pack/smooth daub or grade soil with RMB, and enter precision shaping (F) only when plastering, carving, or fitting joints.

4. Milestone Order to Avoid Scope Explosion


Milestone	Minimum Deliverable	Exit Test
M1: Ground & Drainage	Local heightfield dig/level + runoff moisture	Rain pools in a pit and runs around a ditched pad
M2: Wattle-and-Daub Shelter	Posts, wattle spans, clay daub, ray-probed enclosure	Standing inside stops rain and cuts wind chill
M3: Hearth & Smoke	Open fire inside shelter + ridge vent check	Sealed roof fills with smoke; vented roof stays clear and warm
M4: Root Cellar & Storage	Dug pit covered with timber/turf + vessel placement	Buried crocks stay cooler in summer and above frost in winter
M5: Soil Plots	Continuous moisture + compaction patches	Hoed, watered slope grows crops faster than compacted shade

4. Milestone Order to Avoid Scope ExplosionExport to Sheets
If you'd like, I can draft the headless C++17 header native/sandbox/homestead.h covering the local ground patch, structural spans, and hemisphere-ray enclosure probe.
