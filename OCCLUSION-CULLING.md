# TES3MP 0.8.1 + software occlusion culling

This is a fresh TES3MP 0.8.1 tree (branch `occlusion-culling`) with the Masked
Occlusion Culling work from `kartoffels-ci/openmw` (`wip-merged`, topic `msoc`)
backported. The shadow changes from that branch are NOT included.

Only the client renderer is touched. The server (`tes3mp-server`) is unaffected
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

## Places to test

Vivec cantons and walkways, Balmora, Ebonheart, Sadrith Mora, Mournhold
(quasi-exterior, so terrain occlusion is skipped there), Solstheim. Look for objects
that vanish when they should be visible (false occlusion), especially near
doors, archways and canton tunnels, and when the camera is inside or right
against a large building.

## Journal topics after relog (other client fix in this build)

Stock TES3MP only saves topic IDs on the server, so after a relog NPCs still
offered your topics but the journal's Topics tab was empty. This client writes
every topic response you hear to
`Documents\My Games\OpenMW\tes3mp-topics\<server>_<character>.txt` and puts
them back when you log in. Responses heard before you switched to this client,
or on another PC, aren't in the file: ask the NPC again once and they stay.

## Licence

Intel Masked Occlusion Culling is Apache-2.0 (`extern/maskedoc/license.txt`),
which is compatible with TES3MP's GPLv3.
