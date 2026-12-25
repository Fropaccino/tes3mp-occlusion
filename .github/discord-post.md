**Game build 9: TES3MP 0.8.1 + occlusion culling**

⚠️ **AI-generated:** this occlusion culling port to TES3MP 0.8.1 was done by AI (Claude, by Anthropic). It's experimental, so keep your backup and report anything odd here.

This client build skips drawing buildings, objects and terrain that are hidden behind other things, which can raise your FPS in busy areas like Vivec and Balmora. Names above heads, titles and party bars only show with this build. Only the client is changed, so it connects to Morrowind Together just like the normal one.

**New in build 9:** when you're in a party, you see everyone's health, magicka and stamina in the top right corner, no matter how far apart you are. Turning off the HUD (F11) hides the bars. Titles above heads now have their own colors.

**Download:** {{URL}}
Get `TES3MP-0.8.1-occlusion-win64.zip` (Windows 64-bit).

**Installed the game with the launcher?** If you already have this build, press **Play** and the launcher updates it. If not, click **Install game**, then **Update**. You don't need the steps below.

**Install by hand**
1. Close the game and the launcher.
2. Make a backup copy of your TES3MP folder (the one the launcher uses).
3. Extract the zip, then copy everything inside the `TES3MP-0.8.1-occlusion` folder into your TES3MP folder. Replace files when asked.
4. Open `Documents\My Games\OpenMW\settings.cfg` in Notepad and add this line under `[Camera]`. If there's no `[Camera]` line, add both lines at the end of the file:
```
[Camera]
occlusion culling = true
```
5. Start the launcher and connect as usual.

**To undo:** set `occlusion culling = false`, or put your backup folder back.

**Problems?** If things disappear that should be visible, or the game crashes, post here with where it happened and your log file from `Documents\My Games\OpenMW`.
