# Our own emotes

`emotes.py` describes every emote as a few key poses (where the hips, hands and feet are, how far the back bends).
`anim.py` turns those into bone rotations on the game's own skeletons, one for people and one for Khajiit and Argonians.

- `MORROWIND_BSA=".../Morrowind.bsa" python3 export.py files/vfs` writes the two `mt_emotes.kf` files that ship with the game.
- `MORROWIND_BSA=... python3 preview.py out.png mtsit hfa 0,1,2 180,90` draws an emote (h man, f woman, a Argonian) at those times from those sides.
- `MORROWIND_BSA=... python3 icons.py files/vfs/mt/emotes` draws the pictures on the emote wheel. A new emote needs a line in its list `ALL` and in files/vfs/CMakeLists.txt.

Group names start with `mt`; the client treats those as emotes (LocalPlayer::playAnimation). The server's emoteMenu.lua lists them.
Needs numpy and Pillow. No game files are included.

## Emotes by dubiousNPC

`mt_emotes_dubious.kf` has the 21 emotes of xEmotes1 from https://github.com/dubiousNPC/Dubious_animation_Repo, which dubiousNPC gives away under CC0. Thank you!
The movements are as made; `dubious.py` gives them our names (`mtd...`) and adds a short way from the standing pose and back.

- `MORROWIND_BSA=... python3 dubious.py <unpacked xEmotes1.zip> files/vfs` writes the two files again.
- Their pictures come from the list `DUBIOUS` in icons.py.
