# GX Practice ROM

Save states and practice settings for F-Zero GX: press one button in a race to pause, save or load with the D-pad, and drive on.

This is an early version (v0.1.13). It is a fan project, not made or approved by Nintendo. **It contains no game files, and there is no ISO to download here.** The patcher makes the practice ISO from your own copy of the US version of F-Zero GX (GFZE01).

## Get it (Windows 10 and 11)

1. Download [GX-Practice-Patcher.exe](patcher/GX-Practice-Patcher.exe?raw=true). There is nothing to install.
2. Open it and drop your F-Zero GX ISO on it. It must be an unchanged US disc as ISO or GCM; Dolphin turns RVZ and other compressed images into an ISO with Convert File.
3. Press **Make Practice ISO**. It takes a few seconds and about 1.4 GB. Your own ISO is only read, never changed.

The patcher looks here for a newer version each time you open it, installs it by itself, and then offers to update your practice ISO with one click. It sends nothing about you or your files. Windows may warn that it does not know the program, because it is not signed: More info, then Run anyway.

The new ISO holds your game: don't share it. The patcher itself holds no game files.

## What it does

Press the button you chose for the **spin attack** in the game's settings. The race stands still until you press it again or load a state, and a small menu shows:

| Button | |
|---|---|
| D-pad left | Save 1 |
| D-pad right | Load 1 |
| L | Save 2 |
| R | Load 2 |
| C-stick left | Rewind (Practice mode) |
| D-pad up, down | Game speed, 5 % faster or slower (Practice mode) |
| Start | Practice Settings (Practice mode) |

A countdown of one second runs before the race goes on, after a load and after closing the menu.

**Practice Settings** is a new line in the pause menu of Practice mode:

- Track, machine and machine color: choose, then A starts a new race with them. Six ready-made custom machines are in the list: Gallant Star -G4, Quick Star -G4, Omega Gantlet -V2, Omega Bruiser -V2, Heavy Star -G4 and Hard Banger
- Energy: what you have now, and what you have after a load
- Open this menu first when you pause
- Countdown before the race goes on: off to 10 seconds
- Speed after a load: as saved, or a speed you choose
- Game speed: 5 to 100 %, in steps of 5
- Boost from lap 1, and infinite boost (boosting uses no energy)
- Boost trainer: a meter, a color flash on the speedometer, or both, and how much of the boost the meter shows before its end
- Screen display: show, hide, move (with the C-stick or the D-pad) and resize every part, or go back to the original game's look
- Favorite saves: keep up to 12 save states in a list, for any track. Loading one takes you to its track, machine and rivals first
- Auto rewind: on by default, see below
- Music: the track's own, off, all 84 songs shuffled, or any song of the game: 12 tracks and their final laps, classic, story and menu songs, and the themes of all 41 pilots
- Ghosts: race the staff ghost, or a ghost or replay file from a memory card, in Practice; its racing line can be shown on the road, behind it or the whole lap, with its width, opacity and how long it stays
- Four replays of Brave are included (Port Town Aero Dive 1:29.454 and Long Pipe 1:59.066, Casino Palace Double Branches 1:59.758, Aeropolis Screw Drive 0:45.994): A races them, X watches them
- Replays: the game's replay menu shows them with the practice display, the recorded inputs included. X stops the replay and opens the display settings, Y hides or shows the display
- Solid Objects: red lines on everything off the road that you can really hit
- Machine hitbox, in two parts: "Hitbox: Rails" is a green frame whose corners touch the road and rails, "Hitbox: Scenery" is a yellow ball that hits solid objects
- Each of these three outlines is switched on by itself or together with the others, from 10 to 100 % opaque
- Unlock everything: on by default. Your save file is not changed by it

**Rewind**: in Practice mode a state is saved by itself every 5 seconds. Open the menu and push the C-stick left to go back to it, once more during the countdown to go back further.

**On-screen data**, each part on its own: triggers, control stick, buttons, grip and air state, boost info, speed 224, exact energy, checkpoints, yaw, exact speeds and coordinates. It keeps its shape on a 16:9 screen when the game is set to widescreen.

**The boost trainer** helps with chaining boosts. The best timing is to hold the accelerator to the last frame of a boost, let go for exactly the wait that follows (0 to 10 frames, longer at higher speed), then press the accelerator and boost together. The meter counts down to that moment and shows how many frames early or late each of the three inputs was: green is perfect, yellow is 1 or 2 frames off, red is more.

- Save states work in Grand Prix, Time Attack, Practice, VS and Story Mode.
- A state holds the whole race: your machine, the other racers, the clock and the track's moving parts.
- **Time Attack records are safe.** After you load a state, that run cannot change the ranking, best lap or top speed. Retry, and runs count again.
- **Replays can still be saved.** If a state was loaded in the run, this ISO shows a small SAVE STATES USED while the replay plays. The original game plays the same replay without showing the mark.

## Good to know

- Because the spin attack button opens the menu, it does not spin while you drive.
- Tested in Dolphin only. It is made to fit a real console's memory, but nobody has confirmed it on a GameCube, a Wii or Nintendont yet.
- Save 1 and 2 cannot be loaded after the goal, on another course, or after leaving the race. Favorites can be loaded from any track in Practice mode. No state is kept when you turn the game off.
- The music does not go back when you load, and slow motion does not slow the sound.
- The practice settings go back to normal when you turn the game off.
- Ghosts, and Grand Prix and Story progress, are not blocked or marked after a load.
- It has the same game ID as the original, so both use the same save file. Back up your save first.

## Building it yourself

You need Python 3, [Zig](https://ziglang.org) (set `ZIG` to the path of its program), your own ISO, and the [F-Zero GX decompilation](https://github.com/karamzov123/fzero-gx-decomp) in `reference/fzero-gx-decomp`.

```
py -3 tools/disc.py "your.iso" get game/GFZE01
py -3 tools/build.py
py -3 tools/make_iso.py "F-Zero GX Practice.iso" "your.iso"
```

`py -3 tools/make_patcher.py 0.1.13` then builds the patcher, with the C# compiler that is part of Windows.

These steps are for the US version. The Japanese one (GFZJ01) can still be built by setting `REGION=J`, but the US version is the one being worked on.

Your ISO is only read, never changed. The folders `game` and `build` and the new ISO hold parts of your game: don't share them.

`src/practice.c` is the mod, a small program the game loads at the start.

## Thanks

To the F-Zero GX decompilation project and the F-Zero GX modding community. Programmed with the help of AI (Claude).

F-Zero is a trademark of Nintendo. No licence has been chosen for this project yet, so please ask before reusing the code.
