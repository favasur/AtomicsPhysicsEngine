// What the start menu says about the newest versions, newest first. A new version gets a new block at the top.
#pragma once

struct News {
  // without text: the heading of a version
  const char *title, *text;
};

static constexpr News NEWS[] = {
  { "Release 26.26: interior physics, faults and earthquakes, seasons, 600 km planet, Ember polish", nullptr },
  { "Planetary interior physics",
    "A headless interior model builds a radial density, pressure, gravity and temperature profile from the planet radius, with crust, mantle and core layers, mantle plumes, melt and four body presets. An Earth-analogue mode keeps Earth-like surface gravity and pressure on any sized world." },
  { "Faults, subduction and earthquakes",
    "Rock failure follows Mohr-Coulomb friction and Anderson fault styles, capped by ductile creep from the interior temperature so earthquakes shut off around 300-450 C. Subducting slabs carry a cold core that stays brittle down to the 660 km-equivalent deep-quake limit, and fault patches run stick-slip or rate-and-state cycles with stress transfer, cascades and moment magnitudes. Lengths and rates scale with the radius, so 120 km and 600 km worlds share the same rupture pattern." },
  { "Living ground in Survival",
    "The Survival planet now builds a whole plate mosaic from its seed: rigid plates on the sphere, boundaries where they collide, pull apart or slide past, a thrust, normal or strike-slip fault along each boundary, and a cold slab sinking under every convergent one. Earthquakes load and snap along these faults, hand stress to neighbouring faults, shake the view and boom through the rock when felt near you. Over geological time fault activity drives the plate motions: rotation vectors and plate cells shift, boundaries move, new faults are born and old ones retire, and an active plate can split while close plates merge, so the mosaic is not fixed. Large earthquakes grow fresh scarps and pressure ridges along their fault on the ground itself, staying through later epochs. Mountains, trenches, rift valleys and transform troughs follow the boundaries, and the plate world is not tied to where you start. The journal (Esc) shows the plates, the nearest boundaries and slab, fault loading, plate-epoch changes and quake history. The survival save is unchanged." },
  { "Volcanoes in Survival",
    "Plate boundaries and hotspots now feed real magma systems. Mantle rock melts where the pressure- and water-shifted solidus crosses the interior temperature: dry decompression melting under ridges and hotspots makes fluid basalt shields, and water released by a sinking slab flux-melts the wedge above it into sticky andesitic to rhyolitic stratovolcanoes. Melt drains with buoyancy into a shallow chamber whose overpressure grows until it cracks the roof; silica and dissolved gas set the Arrhenius viscosity and the Henry's-law gas fraction, so runny lava oozes into broad low cones while gas-rich sticky melt fragments into ash columns and steep cones. A large drain can collapse a caldera and sink the summit. Cones, craters and calderas are part of the shared ground on CPU and shader, eruptions are announced in the HUD and journal, and the volcano world scales with planet radius." },
  { "Steam vortex rings",
    "Clean gas puffs from low-viscosity basaltic vents can pinch off into volcanic vortex rings like those at Etna and Stromboli. Rings form near the lab formation number (slug length over vent diameter about 4), climb on their own circulation with steam buoyancy and impulse, widen by entrainment, drift and tilt in the wind, and turn white when cooling water vapor condenses past the dew point. Survival announces new rings and the journal reports their size, altitude, cloud fraction and how many still rise. Ring sizes and circulations scale with planet radius, with ambient temperature and gravity taken from the interior surface profile." },
  { "Seasons and UTC clock",
    "A Gregorian UTC calendar drives seasonal sun angle, air temperature, snow cover, freeze and foliage shader effects. Clock sync settings let the clock follow the real world or run on its own. Survival night and sleep now respond to the season and the hour." },
  { "Home planet at 600 km",
    "The home planet scales to a 600 km default radius with runtime radius scaling, and the groundwork for a deterministic procedural planet catalog is in place. Ember grass fire and voxel surface lighting are refined." },
  { "Engine folder rename",
    "native/beach is now native/engine, and all includes across the engine and sandbox follow the rename." },
  { "Version 1.10: the Construction Update", nullptr },
  { "Furnish your house",
    "33 new things to build in Survival: chairs and beds, shelves and tool racks that show what is on them, rugs, jugs, lanterns, "
    "ceiling beams, curtains, shutters and glass windows. Small things stand on tables, shelves and the mantel." },
  { "A hearth of your own",
    "Stone, with a chimney that smokes over the roof. It warms the room, roasts meat and heats a pot of stew. Sit by it for a "
    "while in a furnished room and you are rested: hunger, thirst and cold come slower." },
  { "Carve your walls", "Hang up a panel or set down a figure, take the knife and carve it, eight patterns in all." },
  { "A new crafting screen", "Planks, sticks and scrap, with a picture of everything you can make. Press Tab." },
  { "Bring the Survey home", "Take their drums, crates and tents apart for the house. Their map table shows caves, camps and ruins near you." },
  { "Crash repaired", "Changing the interface size or the size of the window could end the game." },
  { "Version 1.9.2", nullptr },
  { "The Sandbox planet is back to its old size",
    "600 km in radius, with continents and their gaps scaled in proportion. The world you had before 1.9 is there again." },
  { "Version 1.9.1", nullptr },
  { "Window or full screen", "Under Settings, Picture: play in a window, in a borderless window or in full screen." },
  { "Version 1.9: Survival grows up", nullptr },
  { "Ore and iron",
    "Mine copper, coal and iron in the caves, smelt them in a furnace of stone and clay, and hammer the glowing bar into shape "
    "on an anvil. Tools and weapons of copper and iron, a crossbow and a lantern." },
  { "Building",
    "Press B. Shelters of sticks, leaves or canvas for the first night; then walls of wattle, planks, logs and stone, floors, stairs, "
    "roofs and foundations that follow a slope. The hammer raises a wall to a better one." },
  { "Real caves", "Ways in through outcrops of rock, layered walls, veins of ore, crystals, a great hall." },
  { "Hunting", "Deer, stags, hares, foxes and boar live on the planet. Hides dry to leather on a rack." },
  { "Your mark", "Cut notches into a handle you carved. Every tool is held and swung in its own way." },
  { "Creative mode", "Under Settings, Cheats: everything in Survival is free, nothing hurts, and you can fly." },
  { "A lost survey crew", "Pages of their journal lie in camps and caves, and tell what happened and how things are made." },
  { "Sandbox: dig and carry",
    "Press F2 to dig with the left mouse button and place with the right one. F3 picks what you place, F4 crafts. By favasur." },
  { "Version 1.8.1", nullptr },
  { "Real sounds",
    "Recordings of wind, trees, breaking ice, fire, axes, falling rock, thunder, birds, crickets and frogs. In the cold you may "
    "hear a frozen lake call. Steps on gravel, grass and moss are silent." },
  { "Version 1.8", nullptr },
  { "New menus",
    "A new start menu, and the settings and the Esc menu made anew: larger letters that grow with the window, and a line that "
    "says what each setting does." },
  { "DirectX 12 and OpenGL",
    "The game can now run on either of them as well as on Vulkan. Choose under Settings, Picture: Graphics. Left on "
    "Automatic, it takes DirectX 12 on AMD cards, and changes over by itself after a crash." },
  { "Shader packs",
    "Packs for Iris and OptiFine light the planet. The new page Shader packs shows how in three steps. With Vulkan only." },
  { "Starts on more PCs",
    "If the graphics do not start, the game starts again by itself with another kind. The window fits small screens, and the "
    "quality is chosen with more to spare." },
  { "Better water", "Breakers and foam run on smoothly from the water near you into the sea beyond." },
  { "Version 1.7", nullptr },
  { "Survival", "A second game on a small, dense planet: gather, craft, hunt, fish, build a house and mine in caves." },
  { "Carving", "A knife takes the wood off a stick stroke by stroke, until it is a spear or a bow." },
  { "Two new planets", "Rime, all ice, and Ember, all heat, both made of smooth stone and ice." },
  { "Crash at the start",
    "Another repair for the crash that ends in VkResult -4. If it still happens twice, the game starts with simpler "
    "shaders, and saves\\crash.txt now names the exact culprit: please send it." },
  { "Version 1.6", nullptr },
  { "AMD graphics cards",
    "A likely fix for the crash at the start. If the game still stops, it writes saves\\crash.txt: please "
    "send that file with your report on GitHub." },
  { "Livelier sea", "Waves of the wind run between the swell and the ripples, and the swell comes in groups." },
  { "Calmer distance", "Trees and plants blend from one level of detail to the next instead of popping." },
  { "New sounds", "Breaking stone, blasts and thuds are made anew. In space everything is dull and quiet." },
  { "Moon and tides", "When the moon is gone, the sea hears of it 1.3 seconds later, as light would tell it." },
  { "New start menu", "With settings you can change before you play, and this page." },
  { "Version 1.5", nullptr },
  { "A living planet", "Forests, jungle, cherry woods, desert, canyons, meadows, snow and ice lakes, each in its own climate." },
  { "Explosions and smoke with depth", "Fireballs roll and turn to soot, and big blasts make a mushroom cloud." },
  { "Fire", "Campfires, burning wood, grass and trees. Laser eyes set things alight." },
  { "Chop and break", "Fell trees and driftwood with the axe, crack ice, break rocks." },
  { "Dive into things", "From the surface of an object down to its molecules." },
  { "Recorder", "F9 films the game with smooth frames and more detail than it can play live." },
  { "Chooses its own quality", "The game looks at your PC and picks settings that suit it." },
};
