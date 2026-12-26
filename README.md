# The Legend of Spyro: A New Beginning — PC port

A native Windows version of the original Xbox game, made by static
recompilation with [xboxrecomp](https://github.com/sp00nznet/xboxrecomp): the
Xbox program is translated to C ahead of time and runs directly, not in an
emulator.

> **This is a fork.** The original PC port is
> [spyro-anb-pc](https://github.com/Starkka15/spyro-anb-pc) by
> [Starkka15](https://github.com/Starkka15), who got the game running on PC and
> invited others to build on it. This fork does that: it adds features, comfort
> and fixes on top of that work, and goes its own way from there. It would not
> exist without the original. Problems you find here belong to this fork, so
> please don't report them to Starkka15.

**This repository contains none of the game.** You need your own copy of The
Legend of Spyro: A New Beginning for the original Xbox (title VU-074,
version 1). Setup copies the game's files from a folder, a disc drive, or an
Xbox disc image (.iso, full or trimmed) and checks the version first.

> **Early days.** Only the first level has been played through. Expect bugs
> later in the game.

## Playing

This fork has no download yet: build it as described below. The original port's
Setup is on [its Releases page](https://github.com/Starkka15/spyro-anb-pc/releases).
The first time it starts, the game asks where your copy of the game is. Windows
10 or 11 (64-bit) with a DirectX 11 graphics card.

- Keyboard and mouse, any XInput controller, or a DualSense / DualShock 4
  (USB or Bluetooth, read directly, no extra software). Keys can be changed in
  `mkb.ini`.
- PlayStation controllers can be remapped in the F1 menu or `controller.ini`,
  including the DualSense Edge's back and Fn buttons: pick what each button does
  while you play. Menus keep the buttons as they are.
- On-screen button prompts follow the device you used last, with Xbox,
  PlayStation or Nintendo Switch glyphs for controllers (picked automatically
  for Sony and Nintendo pads, or set under Button prompts).
- **F1**, or **L3 + R3** on a controller, opens the settings and freezes the
  game, sound and cutscenes included, until you close them:
  display mode (windowed, borderless or exclusive), monitor, aspect ratio, render resolution
  (up to 5120x2880), frame rate, VSync, field of view, the picture options below,
  button prompts, the performance overlay, skipping cutscenes, extra
  checkpoints, inverting the camera, keyboard and mouse, and what every
  PlayStation button does. Those apply at once. Widescreen, language, skipping
  the logo movies, console region and the log need a restart, and say so;
  **Restart game** is in the same menu.
- **Any screen or window:** it starts borderless, at your monitor's resolution and
  refresh rate. 16:10, 21:9 and 32:9 are filled with nothing stretched: you see
  more of the world, while the health, menus and movies keep their shape in the
  middle. Drag the window to any size and the picture follows. 16:9 with black
  bars is under F1 > Display > Aspect ratio.
- **Any frame rate:** your monitor's, the Xbox's 60, presets up to 240, your own number, or no
  limit. The game keeps its speed. VSync can be off, on, **VRR** (stays inside a
  G-Sync or FreeSync monitor's range) or **Even frames** (every frame is on
  screen for the same number of refreshes). How fast it gets depends mostly on
  the processor.
- **F11** switches between a window and the fullscreen mode you used last.
- **Save & Quit** in that menu saves with the game's own autosave and closes the
  game. The **PS button** opens the same question from anywhere, unless you gave
  it something else to do. Loading starts you at the last place the game
  autosaved, as it always has.
- **Hold Cross (A, or Space) for a second to skip any cutscene.** A ring in the
  corner fills up while you do. **Start pauses any cutscene**, movies too.
- **Remapped buttons show in the game's prompts**: give a PlayStation controller's
  button another job, and the prompt for that job shows that button. Menus always show and use the original ones.
- **A save before and after every fight** in the swamp, Dante's Freezer, Tall
  Plains and Concurrent Skies. Loading brings you back to that spot with the level
  as you left it, not to the start of the section, and so does dying. Munitions
  Forge has a few more autosaves and checkpoints than the original instead. Boss
  fights and the flying levels keep the game's own saves.
- **Shorter loading:** a level loads in less than half the time.
- **A wider view**, up to 40 degrees more.
- **A cleaner picture**, each part with its own setting under F1 > Display:
  **anti-aliasing** (SMAA) that leaves the health and magic alone, **texture
  filtering** that keeps far-off ground sharp and still, **sharp scaling** from the
  render resolution to the screen, and, off until you want them, **ambient
  occlusion** (soft shade in corners and under things), **glow** around fire, magic
  and crystals, and **sharpness**.
- **F12** takes a screenshot of the game without the menu or overlay, and
  **F10** hides the health and magic display for a clean picture.
- **Backups of your saves**, made when the game starts if they have changed
  since the last one. The ten newest are kept, and Save & Quit can go back to
  any of them.
- **Damage to Spyro** can be a quarter, half, one and a half times or double.
  Normal is the original game.
- **Reduced enemies** makes the long fights end sooner: enemies stop coming back
  after a wave or two, which is about half as many in those fights. Doors still
  open and you still get the same upgrade gems. Smaller fights stay as they are.
  Off is the original game.
- **Weaker enemies** makes the game easier: leaders, commanders, brutes,
  dreadwings and other tough enemies take a quarter to a half fewer hits.
  Soldiers and bosses stay as they are. Off is the original game.
- **When you switch away** the game can keep playing, go quiet, or pause.
- The light bar of a PlayStation controller takes the colour of Spyro's breath,
  and flashes red when he is badly hurt.
- **A Developer tab** in the F1 menu: go to any part of any level without
  touching your save, god mode, endless magic and fury, game speed, every move
  unlocked, and a checkpoint wherever you stand.
- The pause menu no longer offers "Enable Autosave" once autosave is on.
- **Each save has its own camera and controls**: inverting the camera or flight,
  vibration, slow motion, the mouse camera and what every PlayStation button does.
  They are kept the moment you change them, where the original forgot whatever you
  changed since its last autosave, and can be changed once a save is loaded. A new
  game starts with the original's controls and the port's additions, such as the
  DualSense Edge's back buttons. Sound volumes and subtitles are the same for
  every save.
- The right stick's up and down can be inverted for the camera too.
- The performance overlay goes from an fps counter through frame times and a
  graph to a full view with processor, graphics card and memory use.
- The game starts in borderless fullscreen, on the monitor it was on when you closed it.
- Controllers can be plugged in and out at any time; unplugging the one in use
  pauses the game.

### Dubbed cutscenes from the European PS2 disc

The Xbox game's cutscenes only have English voices, and some of its
translated text was left in English. The European PS2 release (SLES-54359,
"Europe, Australia") has the cutscenes dubbed in French, Spanish, German,
Italian and Dutch and finishes more of the text, so the game can borrow
them from it:

1. Install the game as usual from your Xbox copy.
2. In the F1 menu, under Game, choose **Add PS2 voices and text**, then the disc in
   a drive, a folder with its files, or an `.iso` of it.
3. Pick the language under **Language**.

It takes about 700 MB of disk space. Nothing from the PS2 disc is needed
afterwards, and it changes nothing in the game's files: the voices and text
are read from the `lang` folder beside the game. The US PS2 disc won't work;
its cutscenes are English only. Italian also gets the port's own fixes for
the lines both releases left in English.

The port also rewords the few lines that talk about the Xbox console (the
autosave warning, the Dashboard) for PC, in every language, with or without
the PS2 disc.

See [installer/README.txt](installer/README.txt) for the full player notes.

## Building

Needs Visual Studio 2022 or its Build Tools (C++, x64 tools), CMake 3.20+, Python 3 with Capstone,
and your own copy of the game. The first configure downloads RmlUi and FreeType.

1. Clone the runtime branch beside this repository:
   `git clone -b spyro-anb-1.0.0 https://github.com/tojala1998/xboxrecomp ../xboxrecomp`
2. Put the game's files in `game_files/` (with `default.xbe`).
3. Generate the code from your XBE, from the xboxrecomp folder:

   ```
   py -3 -m tools.xbe_parser <port>/game_files/default.xbe --json <port>/game_files/default_analysis.json
   py -3 -m tools.disasm   <port>/game_files/default.xbe --seed-functions <port>/tools/seeds.json --force
   py -3 -m tools.func_id  <port>/game_files/default.xbe
   py -3 -m tools.abi_analysis <port>/game_files/default.xbe
   py -3 -m tools.recomp   <port>/game_files/default.xbe --all --split 250 --gen-dir <port>/src/recomp/gen
   ```

4. `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` then
   `cmake --build build`.
5. Optional: `ISCC installer\spyro.iss` (Inno Setup 6) builds Setup.

The generated code is the game's code translated, so it is never committed:
`src/recomp/gen/` stays local.

## Credits and licenses

The Legend of Spyro: A New Beginning was developed by Krome Studios and
published by Sierra Entertainment; Spyro is a trademark of its owner. This
port is not affiliated with or endorsed by any of them.

The original PC port is the work of
[Starkka15](https://github.com/Starkka15/spyro-anb-pc) and is GPL-3.0
([LICENSE](LICENSE)). This fork as a whole, the changes to its files and the
finished program included, stays GPL-3.0.

The parts of this fork written from scratch are also free to use under the MIT
license ([LICENSE-MIT](LICENSE-MIT)). Those files say so at the top:

- the menu, quit prompt and overlay: `src/menu.cpp`, `src/menu.h`, `res/ui/menu.rcss`
- the performance numbers: `src/perf.c`, `src/perf.h`
- saving, checkpoints, cutscene skipping and the camera: `src/game_link.c`, `src/game_link.h`
- the saves before and after fights: `src/fight_saves.c`, `src/fight_saves.h`
- frame rates: `src/framerate.c`, `src/redirect.h`
- field of view, damage, the light bar and switching away: `src/extras.c`, `src/extras.h`
- reduced and weaker enemies: `src/fights.c`, `src/fights.h`
- ambient occlusion, glow, sharpening and scaling: `src/gpu_post.c`, `src/gpu_post.h`
- screenshots: `src/shot.c`, `src/shot.h`
- backups of the saves: `src/backup.c`, `src/backup.h`
- the settings each save has: `src/save_settings.c`, `src/save_settings.h`
- the Developer tab and the pause menu: `src/dev.c`, `src/dev.h`

`src/setup.c`, `src/import.c` and `src/dubs.c` come from the original port's
launcher and are GPL-3.0 like the rest of it.

The xboxrecomp runtime is MIT
and includes components from xemu under the LGPL 2.1; see
[installer/LICENSES.txt](installer/LICENSES.txt).

The settings menu is drawn with [RmlUi](https://github.com/mikke89/RmlUi) (MIT)
and [FreeType](https://freetype.org) (FTL), in the Alegreya Sans and Cinzel
fonts (SIL Open Font License, texts in `res/ui`). Using RmlUi over the game
frame follows [Soulbrandt](https://github.com/JonathanDC64/Soulbrandt)'s menu.

Anti-aliasing is [SMAA](https://github.com/iryoku/smaa) by Jorge Jimenez, Jose I.
Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez (MIT, in `src/smaa`).
The ambient occlusion follows the method of *Practical Realtime Strategies for
Accurate Indirect Occlusion* (Jimenez, Wu, Pesce and Jarabo, 2016).
