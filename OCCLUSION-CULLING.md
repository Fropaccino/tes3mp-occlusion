# TES3MP 0.8.1 + software occlusion culling

This is a fresh TES3MP 0.8.1 tree (branch `occlusion-culling`) with the Masked
Occlusion Culling work from `kartoffels-ci/openmw` (`wip-merged`, topic `msoc`)
backported. The shadow changes from that branch are NOT included.

Only the client is touched: the renderer, and the physics library (see below).
The server (`tes3mp-server`) is unaffected
and does not need rebuilding; players without this build are unaffected too.

## Keep it separate from your existing build

Unpack this folder somewhere new (e.g. `C:\tes3mp-occlusion` or
`~/tes3mp-occlusion`) and use a new, empty build folder for it. Don't point it at
your existing build directory or CMake cache. Build it the same way you
build stock TES3MP 0.8.1 (same dependencies, same CrabNet).

The settings file is shared with your normal OpenMW/TES3MP install, but the
new settings default to off, so your existing build ignores them.

## Turn it on

Add to your `settings.cfg` under `[Camera]`:

    occlusion culling = true

Useful while testing:

    occlusion debug overlay = true    # depth buffer shown bottom-left
    occlusion debug messages = true   # stats in the log every 300 frames

All other options and their defaults are documented in
`files/settings-default.cfg` under `[Camera]`. Settings are read at startup, so restart after changing them.

## What changed vs. the upstream fork

- Settings use the 0.47 `Settings::Manager::get*` API, with the same clamping
  as the upstream sanitizers.
- `SceneUtil::NodeCallback` (header only) was backported from OpenMW 0.48.
- The main viewer camera is now named `SceneCam` (`Constants::SceneCamera`), so
  shadow/water/RTT cameras are skipped. This is the part most worth watching
  in-game: water reflections and shadows should not flicker or pop.
- Terrain occluder: no ESM4/worldspace argument (0.47 storage API).
- Door detection uses `typeid(ESM::Door)` (0.47 has no ESM4 doors).
- Object paging caches its occluder settings once instead of reading them
  per chunk on worker threads.

## Chat bubbles and health bars (build 11)

What players nearby say shows in a bubble above their head for a few seconds, if
the server sends it. Enemies in a fight, and whoever you are dueling, have their
name, level and health above their head. Turning off the HUD (F11) hides both.
To turn them off for good or change the distance, add this to `settings.cfg`:

    [Chat Bubbles]
    enabled = false

    [Health Bars]
    enabled = false
    max distance = 3000

## Party markers and pings (build 11)

Party members have a marker in the world with their name and distance, also behind walls and far away. The party
ping key (G, "Party Ping" in Options > Controls) marks what's in the middle of the screen for the party. The server
sends both as the records `mt_partypos` and `mt_ping`. To turn it off:

    [Party Markers]
    enabled = false

## Party bars (build 9)

The health, magicka and fatigue of the other members of your party are shown in
the top right corner, wherever they are, if the server sends them. Turning off
the HUD (F11) hides them. To turn them off for good, add this to `settings.cfg`:

    [Party Bars]
    enabled = false

The server can also give each title above a head its own color.

## Names above heads (build 8)

Other players have their name above their head, with the title they wear under
it if the server sends one. Names are hidden behind walls, too far away, and for
invisible players, and turning off the HUD (F11) turns them off too. To turn them
off for good or change the distance, add this to `settings.cfg`:

    [Name Tags]
    enabled = false
    max distance = 4000

The server can let you see your own name and title in third person too (build 19).
The voice chat icon then shows above your own head as well while you talk (build 20).

## Talking mouths and smoother players (build 14)

The mouth of a player moves while they talk on voice chat. Other players move
evenly on a bad connection, shown slightly in the past. To turn them off, add
this to `settings.cfg`:

    [Other Players]
    talking mouths = false
    smooth movement = false

## Loading pictures and tips (build 14)

While the game starts, it shows the pictures `mt/loading*.jpg`, the logo `mt/logo.png`
and a line from `mt/tips.txt` in `resources/vfs`. More pictures and tips can be added there.

## Things that vanished at some angles (fixed in build 7)

Up to build 6, people and objects could vanish while in plain view, for example
on the narrow stairways of Narsis' waterfront. Three causes, all fixed in build 7:

- Buildings hid things with a simplified copy of themselves, with vertices moved
  by up to a couple of hundred units. It could close up a stairway or a gap.
  Now their real triangles are used, without the smallest ones.
- Walls also hid things from behind, where the game doesn't draw them (camera
  pushed into a wall).
- Surfaces closer to the camera than the near plane aren't drawn, but still hid
  things.

`occlusion occluder shrink factor`, `mesh resolution` and `max mesh resolution`
are gone. `occlusion occluder min triangle size` and `max mesh triangles` are new.

## Physics threads (build 6)

Builds up to build 5 used a Bullet library without multithreading, so
`async num threads = 2` under `[Physics]` was cut to 1 and the game had to wait
for the physics thread on every ray cast. Build 6 uses the thread-safe library,
like the official TES3MP 0.8.1.

## Finding out what is slow (build 6)

The client log (`tes3mp-client-*.log` in `My Games/OpenMW`) gets a `Speed:` line
every 5 seconds while the game runs below 30 FPS, and otherwise once a minute.
It lists the average time per frame in milliseconds for each part of the game,
including the graphics card.

## Places to test

Vivec cantons and walkways, Balmora, Ebonheart, Sadrith Mora, Mournhold
(quasi-exterior, so terrain occlusion is skipped there), Solstheim. Look for objects
that vanish when they should be visible (false occlusion), especially near
doors, archways and canton tunnels, and when the camera is inside or right
against a large building.

## Journal topics after a login (build 30)

Stock TES3MP only saves which topics a player can ask about. What people answered
was gone after every login, so the journal's Topics page was empty. The client now
reports the answers to the server and gets them back at the next login
(`HeardTopics.hpp`, needs `heardTopics.lua` on the server).

## Licence

Intel Masked Occlusion Culling is Apache-2.0 (`extern/maskedoc/license.txt`),
which is compatible with TES3MP's GPLv3.

## Followers (build 31)

Companions, escorts and summons come along on Recall and Intervention, and when the
server moves the player with the item record `mt_goto` (`mwmp/Followers.cpp`, needs
`followers.lua` on the server). They catch up when they're stuck or far behind, and get
a place beside the player after arriving. Small bars for them are below the party bars
(`GUI/FollowerBars.cpp`, off with `enabled = false` under `[Follower Bars]`). The idea is
from the mod Attend Me by urm.

Actors at the edge of the loaded cells stay where they are while the cell that may hold
their floor isn't loaded (`PhysicsSystem::waitsForFloor`).
