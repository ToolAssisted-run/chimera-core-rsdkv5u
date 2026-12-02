# Retro Engine v5U (Sonic Origins) for Chimera

This repository builds the RSDKv5 decompilation, a decompilation of the
Retro Engine v5 and v5U ("Ultimate", the engine of Sonic Origins), as a game
core for [Chimera](https://github.com/ToolAssisted-run/chimera), a frontend
for tool-assisted speedruns. It plays the older games Sonic Origins carries -
Sonic 1, Sonic 2 and Sonic CD - from Sonic Origins' own data packs, frame by
frame, the same every time, with savestates, rewinding and movies.

Sonic 3 & Knuckles is not played: its game logic is a program inside Sonic
Origins' executable, which no decompilation provides.

The build makes one file, `rsdkv5u.chimeraCore`. Put it in Chimera's
`Cores` folder.

## What you bring

The game's data pack from a Sonic Origins installation, as the project's
firmware: Sonic1u.rsdk, Sonic2u.rsdk or SonicCDu.rsdk, the Game setting
choosing which. In its place you can give a zip of the game's Data folder,
unpacked from the pack (RetroED unpacks it), with anything you add to it.
This package contains none of the games.

**Sound.** Sonic Origins' packs carry no music and no sound effects: Sonic
Origins keeps them in its own sound files, which this core does not read.
The pack alone plays in silence, and the core says so once in the core log
(standard error). For sound, give a zip of the game's Data folder with the
Music and SoundFX folders of the 2013 release (Sonic 1, Sonic 2) or the 2011
release (Sonic CD) added to it.

## Settings

Game, language, screen width (320 to 424 pixels, 424 by default), Plus
content (off by default), the random seed, and the engine's developer menu
(with a Dev Menu control to open it). Each is recorded in the project.

## What it does not do yet

- Sonic Origins' own packs play into their first stages, without sound
  (above): tried with the Switch release's three packs. Its Sonic 1 pack is
  byte for byte the one a report gave from the PC release. The tests in CI
  run on two small games written for this core.
- The standalone releases' packs are refused, and the refusal names the
  core that plays them: rsdkv4 for Sonic 1 and Sonic 2 (2013), rsdkv3 for
  Sonic CD (2011).
- Sound from Sonic Origins' own sound files: they are CRI ADX2 banks whose
  audio is encrypted, and the core reads none of them. A zip of the Data
  folder plays whatever music and effects you put in it.
- Mods: the decompilation's mod loader is off.

[docs/PLAN.md](docs/PLAN.md) says what was decided and measured,
[docs/BUILDING.md](docs/BUILDING.md) how to build and test it.

## Licence

This repository's own files are MIT. The engine is the RSDKv5 decompilation
(by Rubberduckycooly and chuliRMG, of the Retro Engine v5 and v5U by Evening
Star), under its own licence in [LICENSE-RSDK.txt](LICENSE-RSDK.txt): no use
for profit, credit to its authors, downloadable content off by default, no
game assets distributed. A package built from here is under those terms.
[LICENSE](LICENSE) says what each part is under.
