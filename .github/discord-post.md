**Game build 28: TES3MP 0.8.1 + occlusion culling**

⚠️ **AI-generated:** this occlusion culling port to TES3MP 0.8.1 was done by AI (Claude, by Anthropic). It's experimental, so keep your backup and report anything odd here.

This client build skips drawing buildings, objects and terrain that are hidden behind other things, which can raise your FPS in busy areas like Vivec and Balmora. Names above heads, titles, party bars and everything new below only work with this build. Only the client is changed, so it connects to Morrowind Together just like the normal one.

**New in build 28:**
- 21 new emotes, like curtsy, thumbs up, tip hat and despair.
- The emote wheel (hold **B**) has a third ring, so all 43 emotes are on it.

**Credits:** all 21 new emote animations were made by **Dubious**. Check out their work: <https://github.com/dubiousNPC/Dubious_animation_Repo>

**From builds 14 to 27:** a search bar in containers, "Repair All" at smiths, more than one Mark, a quest menu (**L**), trading.

**Download:** {{URL}}
Get `TES3MP-0.8.1-occlusion-win64.zip` (Windows 64-bit).

**Installed the game with the launcher?** The launcher installs this by itself while it's open and the game is closed. You don't need the steps below.

**Install by hand**
1. Close the game and the launcher.
2. Make a backup copy of your TES3MP folder (the one the launcher uses).
3. Extract the zip, then copy everything inside the `TES3MP-0.8.1-occlusion` folder into your TES3MP folder. Replace files when asked.
4. Open `Documents\My Games\OpenMW\settings.cfg` in Notepad and add this line under `[Camera]`. If it isn't there, add both lines at the end:
```
[Camera]
occlusion culling = true
```
5. Start the launcher and connect as usual.

**To undo:** set `occlusion culling = false`, or put your backup folder back.

**Problems?** If things disappear that should be visible, or the game crashes, post here with where it happened and your log file from `Documents\My Games\OpenMW`.
