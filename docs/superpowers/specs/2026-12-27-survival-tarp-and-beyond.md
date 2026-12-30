# Survival: tarp on posts, and what else belongs (2026-12-27)

## Intent
Early Survival should feel physical and earned: what you put up in the world should hold up other things. The player's idea is to put up posts and hang a fabric tarp between them as a makeshift shelter, instead of always placing the ready-made standalone `B_TARP`.

## Approaches for the tarp on posts
1. **A build plan that finds two placed posts** (chosen). The player picks "Tarp on posts" from the Shelter strip and aims between two posts they have already put up. The game finds the nearest pair, checks their spacing and ground, and hangs the cloth between them. This rewards the act of putting up posts and reuses the existing build, cost, ghost, shelter and save systems.
2. **Automatically upgrade a placed `B_TARP` when two posts are nearby.** Less player agency, and the standalone tarp already has its own poles, so the two sets of poles would clash.
3. **Free-form cloth pinned to arbitrary points.** Needs cloth simulation and collisions far beyond the current SDF builds.

## Design of "Tarp on posts"
- New shape `B_TARP_POSTS = 153` (`BK_TARP_POSTS = 153`), Shelter tab, recipe `CANVAS 1 + ROPE 1`, description "Canvas tied between two posts you put up". `CANVAS` is already a real Survival item from the survey camp.
- Placement accepts two `B_POST` things standing free or two `B_POST` pieces on a house grid (or one of each), 1.6 to 4.4 m apart on ground within 0.4 m of height. The midpoint must be within reach and clear of trees and other shelters. The song of the ghost says what is wrong: "Put up two posts 2 to 4 m apart" when no pair is found.
- The placed `Thing` stores its midpoint and turn along the line between the posts, and the span in `how` (metres), passed to the shader as `pose`.
- `build.glsl` `tarpBetween(p, seed, span)` ties a sagging, patched sheet of canvas near the tops of the two posts (about 2.35 m), with a lashed rope along the top, guy lines down to stones, and a low eaves edge that sheds rain. You can stand and sleep under it.
- Shelter value around 0.70, close to the standalone tarp, so it keeps rain and cold off while you are beneath it.
- If either post is removed or falls, the tarp comes down with it rather than floating.

## What else should be in Survival, in priority order
1. **Rain catcher under a tarp edge** (`CANVAS + STICK`, empty cup/bucket fills in rain). Links the new shelter to thirst, and gives the tarp a second daytime job.
2. **Sheltered drying** (meat and hides on a rack or line under a tarp dry in drizzle instead of stopping). Makes building a covered work area worthwhile.
3. **Hide or canvas cloak** (`HIDE 2 + FIBRE 2`) that takes the edge off night cold without burning fuel, so early exploration is possible.
4. **Trail cairns and carved signposts** (`STONE + STICK`), especially valuable now that worlds have seeds and you can wander far from camp.
5. **Snare trap** (`STICK 3 + FIBRE 3`) set in the woods, checked the next morning for a hare. Food without having to chase it.
6. **Post lantern hook** (hang `H_HANGLAMP` from a `B_POST` you put up) to light a camp under a tarp.
7. **Whetstone and tool care** at the workbench, restoring edge to an axe or knife over time.
8. **Tripod over the campfire** for `H_COOKPOT`, roasting meat faster and keeping the cook dry under a tarp.

## Constraints
- No loaded assets, no new shader backends: `build.glsl` serves Vulkan, DirectX 12 and OpenGL through the existing translators.
- Keep `survival_1` saves and every existing check working; `B_TARP_POSTS` uses an unused number so no other shape moves.
- Every new control must show a real result, with an honest reason when it cannot be placed.
