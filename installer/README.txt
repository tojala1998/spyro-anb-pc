The Legend of Spyro: A New Beginning -- PC port
================================================

A native Windows version of the original Xbox game, made by static
recompilation: the Xbox program is translated into PC code ahead of time, so
the game runs directly instead of in an emulator.

This port contains none of the game. It needs your own copy of The Legend of
Spyro: A New Beginning for the original Xbox (title VU-074, version 1). Setup
copies the game's files from it: a folder with the game's files, the disc in a
drive that can read it, or an Xbox disc image (.iso, full or trimmed).

It is a fork of the original PC port by Starkka15
(https://github.com/Starkka15/spyro-anb-pc), with more features on top.

Only the first level has been played through, so expect bugs further in.


Playing
-------

Start "The Legend of Spyro - A New Beginning" from the Start menu. If the game's
files aren't there yet, it asks for them first. "Game files and repair"
reinstalls them, adds the PS2 voices, or resets the settings.

  F1            settings (L3 and R3 together on a controller)
  F10           hide or show the health and magic display
  F11           window or fullscreen (remembered; Alt+Enter too)
  F12           screenshot, into the screenshots folder beside the game
  Cross, A      skip a cutscene: hold it for a second (Space on the keyboard)
  Start         pause, in a cutscene too
  PS button     save and quit (it asks first)
  F9            release the mouse (press again to capture it)
  Close window  quit to the desktop (a save in progress is finished first)

An Xbox-style controller (or any controller Windows sees as one) works, and so
do the PlayStation 5 DualSense and PlayStation 4 DualShock 4, over USB or
Bluetooth, with no extra software. Controllers can be plugged in or out at any
time. If the controller you are using is unplugged, the game pauses; plug it
back in, or press a key, to carry on.

The on-screen button prompts show Xbox, PlayStation or Nintendo Switch buttons.
"Button prompts" in the settings sets which; Auto picks PlayStation for a Sony
controller, Switch for a Nintendo one, and Xbox for everything else. Some
controllers present themselves as Xbox ones (many third-party pads, adapters,
Steam Input), so Auto can't tell what they are: choose the style yourself.


Voices and text from the European PS2 disc
------------------------------------------

The Xbox game's cutscenes only have English voices, and some lines of its
translations were left in English. The European PS2 release (SLES-54359) has
the cutscenes dubbed in French, Spanish, German, Italian and Dutch and finishes
more of the text. If you have it, the game can copy both from it:

  1. Press F1 and choose Add PS2 voices and text, under Game.
  2. Choose the PS2 disc in a drive, a folder with its files, or an .iso of it.
  3. Choose the language under Language.

This needs about 700 MB. The PS2 disc isn't needed afterwards, and the game's
own files are not changed: the voices and text are kept in the "lang" folder
beside the game. The US PS2 disc has English cutscenes only and won't work.

Lines that talk about the Xbox console (the autosave warning, the Dashboard)
are reworded for PC in every language, with or without the PS2 disc.


Keyboard and mouse
------------------

  Move            W A S D
  Camera          mouse
  Jump / glide    Space          (Enter in menus)
  Melee attack    left mouse     (Backspace = back in menus)
  Breath (hold)   right mouse
  Ranged breath   E, middle mouse
  Charge          Shift
  Strafe          Ctrl
  Fury            F
  Breath element  1 2 3 4, or the arrow keys
  Pause           Esc
  Skip a cutscene hold Space for a second

On-screen button prompts follow whatever you used last: keys and the mouse
when you play with them, the controller's buttons when you pick up a pad.

Every key can be changed in mkb.ini (F1, Controls, Open key bindings file). The
file explains itself; delete it to get the defaults back.


Settings
--------

Press F1 in the game, or L3 and R3 together on a controller, to change them
while you play. The game stands still until you close them. Most apply at
once; the others say "(require restart)".
They are kept in spyro.ini beside the game, which you can also edit by hand:

  Display mode                Windowed, Borderless or Exclusive; F11 and
                              resizing the window are remembered
  Monitor                     the game opens on the one you closed it on
  Aspect ratio                Auto fills any screen or window, ultrawide and
                              16:10 included; 16:9 keeps the Xbox's shape
  Widescreen                  the game's own widescreen mode (1) or 4:3 (0)
  Render resolution           how many pixels the game is drawn with; Auto
                              matches your screen or window
  Frame rate                  your monitor's, Original (60, the Xbox's), a
                              preset, your own number, or no limit
  VSync                       On: no tearing, slightly more input lag. VRR: for
                              a G-Sync or FreeSync monitor. Even: every frame
                              stays on screen for equally long
  Field of view               up to 40 degrees wider than the original
  Texture filtering           keeps the ground sharp in the distance
  Performance overlay         from an fps counter to a full view with a graph
  Health and magic display    on (1) or off (0); F10 too
  Checkpoint messages         a short note when one of the extra checkpoints
                              is set
  Skip cutscenes              on (1) or off (0)
  Extra checkpoints           saves before and after a fight, and dying or
                              loading brings you back there. Munitions Forge
                              and the bosses keep their regular checkpoints.
                              If a save ever leaves you stuck, turn this off
                              and load it: it starts the section over
  Reduced enemies             on (1): the long fights end sooner, with about
                              half as many enemies. Off (0) is the original.
                              Counts from the next time a level loads
  Weaker enemies              on (1): leaders, commanders, brutes and other
                              tough enemies take fewer hits, which makes the
                              game easier. Off (0) is the original
  Damage to Spyro             Normal (the original), a quarter, half, one and a
                              half times or double
  When you switch away        keep playing, go quiet, or pause
  Invert camera up and down   for the right stick
  Invert camera left and right  the same as in the game's own options
                              The camera, the buttons and the mouse's settings
                              belong to each save: load one to change them
  Controller light bar        the colour of Spyro's breath, on a PlayStation
                              controller
  Skip intro movies           straight to the title screen
  Language                    English, French, Spanish, German, Italian or
                              Dutch; Auto follows Windows
  Button prompts              Auto, Xbox, PlayStation or Nintendo Switch
  Console (spyro.ini only)    US or PAL: what console the game thinks it
                              runs on. PAL makes the game switch languages
                              itself, the way a European Xbox does
  Log                         write spyro.log, for bug reports


Saves
-----

Saves are kept in %LOCALAPPDATA%\xboxrecomp (F1, Save & Quit, Open saves
folder). Uninstalling leaves them alone.

The camera and controls of each save are in SaveSettings.ini in there, and the
spot each save comes back to is in its FightSave file. Without that file, or with
a backup, a save starts at the beginning of its section.

When the game starts, it copies them to the Backups folder in there if they have
changed since the last copy, and keeps the ten newest copies. To go back to one,
choose it under Backup in F1, Save & Quit, then Restore this backup. The game
restarts, and backs up the saves you had first.


If something goes wrong
-----------------------

If the game stops with an error, it writes crash.txt beside the game and says
so. For anything else, set Log = 1 in spyro.ini, reproduce the problem, and
include spyro.log with your report.

The game needs Windows 10 or 11 (64-bit) and a DirectX 11 graphics card. On
"N" editions of Windows, install the Media Feature Pack for the game's music
and movies.


Credits
-------

The Legend of Spyro: A New Beginning was developed by Krome Studios and
published by Sierra Entertainment; Spyro is a trademark of its owner. This port
is not affiliated with or endorsed by any of them.

The original PC port is by Starkka15 and is GPL-3.0; so is this fork, apart from
a few files that are also MIT. Built with xboxrecomp (MIT). It includes code from xemu under the LGPL 2.1;
see LICENSES.txt.
