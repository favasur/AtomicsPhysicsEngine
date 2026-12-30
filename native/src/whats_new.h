// What the start menu says about the newest versions, newest first. A new version gets a new block at the top.
#pragma once

struct News {
  // without text: the heading of a version
  const char *title, *text;
};

static constexpr News NEWS[] = {
  { "Version 1.14: The living planet, by favasur", nullptr },
  { "Made by favasur",
    "Swimming, seasons, lava, the generator, the water of real salt and weight, and the restless planet are the work of favasur, "
    "contributor to this engine." },
  { "Swim",
    "In deep water you float. Space takes you up, Ctrl down, Shift swims a fast crawl. Under water your breath runs out, and hard "
    "swimming tires you." },
  { "Seasons",
    "The sun stands higher in summer and lower in winter. Far north and south it snows and the woods go bare. Pick a season under "
    "Settings, Weather, or let the game follow the date of your computer." },
  { "Lava", "Key 6 pours it. It glows, crusts over, burns what it touches and steams in water. Ember has more of it." },
  { "Generator", "Build one in Survival and feed it charcoal. It heats a copper wire, and its lamps light the house." },
  { "A new look for every menu",
    "Smooth dark glass with soft shadows, from the main menu to the crafting book. Keys spring up under the mouse, what you "
    "choose slides into place, and the land stays in sight behind it all." },
  { "The restless planet",
    "Survival, Restless planet. Its plates move: mountain chains and rifts along their borders, volcanoes that erupt, slopes that "
    "slide, and earthquakes that crack your house. It has a save of its own; the quiet planet stays as it was." },
  { "Version 1.13: Moons and rings of other stars", nullptr },
  { "Every star has its own moon",
    "Rust, ice, sulphur, coal, copper or rose, small and far away or large and low over the land. Its craters lie elsewhere, and you "
    "weigh less on a small one. Fly there and land." },
  { "And its own belt", "Some are thin dust round the planet, others wide fields of rock: coal, stone, iron or dirty ice. Esc, World takes you into it." },
  { "Small worlds with their own land", "At some stars there are two worlds of cubes, at others one or none. Each has its own name and its own hills." },
  { "Warm, dry and drowned planets", "How warm a planet is, how much it rains and how high its sea stands now shape the land you walk on." },
  { "Go on where you were", "Leave the sandbox at another star and it goes on there, where you stood." },
  { "Version 1.12: Other stars", nullptr },
  { "Jump to another star",
    "Fly out into space, look at a star and press T, or pick Another star under Esc, World. Each has a planet of its own: other "
    "land, another weight, a green, violet or rose sky, woods of gold or red. What you build there is saved." },
  { "Tornadoes, black holes and earthquakes break houses",
    "They pull walls, roofs and trees apart, and the planks fly in the wind. In a zero gravity bubble the ruins float. A black hole "
    "also runs more than twice as fast." },
  { "Chain reactions", "One blast sets off the cans round it. Bombs tick before they go off, and a nuke takes its time to fall." },
  { "See where you dig",
    "A ring on the ground shows where you dig and how wide you pour, how far a power reaches and where a meteor comes down. "
    "You can turn it off under Settings, Sound and mouse." },
  { "Air that bends", "The front of a blast ripples the view, and a black hole bends the land behind it." },
  { "Into the crystal", "Dive into stone or sand down to its atoms: quartz as clouds of electrons. Made by favasur." },
  { "Metals that behave like metals",
    "Copper melts at 1085 degrees and iron at 1538. The furnace shows how hot it is, and a bar cools as real iron does. The numbers "
    "are by favasur." },
  { "Thinner laser eyes", "The beams no longer fill the screen. The flames when you fly back into the air are gone." },
  { "Version 1.11: Zaluskia", nullptr },
  { "The Survival planet in Sandbox",
    "Zaluskia, a small wild world with all your powers: Esc, World. Its air is thin, so you see the curve of the "
    "land from not very high up." },
  { "Trees come down",
    "Every tree can be felled. Cut a notch and it creaks, tips to that side and falls by its own weight. Trim the crown, then chop "
    "the trunk into logs. Better axes cut deeper." },
  { "Cut anything with laser eyes",
    "Draw the beam across a rock and it falls apart in two exact halves; cut those again and pick up the slices. It goes through "
    "logs, furniture and whole houses, and in space through an asteroid: fly between the halves." },
  { "New bark, moss and leaves", "Oaks, birches, firs, willows and redwoods have cracked bark in relief, with moss and lichen on it." },
  { "Old homesteads", "A few furnished houses stand on the large planet. Esc, World takes you to one. Bombs take it apart." },
  { "Broken worlds",
    "Blow up a planet and land on one of the pieces that drift away. There is a belt of loose rocks to visit, and a galaxy in the night." },
  { "Smoke and fire with depth", "Explosions billow, darken and drift off as dust." },
  { "Stone that looks like stone",
    "Cairns, walls, hearths, furnaces and loose rocks break into flat faces with hard edges, and show crystals, beds, cracks and "
    "lichen. Wet stone goes dark instead of shiny." },
  { "Sharper up close", "Grain in stone, wood, bark, metal and the dust of the moon, down to a hand's breadth from your eye." },
  { "New menus", "Slate, bronze and sand, a sign for every power and a globe for every world. All of it is worked out by formulas." },
  { "Around the camp",
    "A tarp on two posts, a rain catcher, cairns, a roasting tripod, a snare, a grindstone, a hide cloak, a lantern on a post and "
    "instruments for wind, shocks, time and weather. Hides dry in the rain only under cover." },
  { "Cave entrances repaired", "From far off or high up they showed as a dark square on the land." },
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
    "120 km in radius, as before 1.9, with everything nearer. The world you had before 1.9 is there again." },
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
  { "Two new planets", "Rime, all ice, and Ember, all heat, both made of small voxels." },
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
