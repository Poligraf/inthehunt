IN THE HUNT (Irem, 1993) for the Pandory DX
Native port of meathax's "In the Hunt for Windows": https://github.com/meathax/inthehunt
Port: https://github.com/Poligraf/inthehunt (branch pandorydx)

WHAT YOU MUST ADD
  Your own MAME ROM archive, named inthunt.zip (or inthunt.7z; inthuntu, kaiteids, inthuntk also work),
  in this folder:  <card>/pandory/inthehunt/   (a roms/ folder inside it works too).
  Start "inthehunt" from the front end. The first start checks the archive (hashes) and imports it into
  the folder "world" (about 8 MB). The game starts by itself afterwards. No ROM data is shipped here.

CONTROLS (cabinet)
  Player 1: arrows move, A = button 1 (shoot: torpedo), B = button 2 (charge: missile).
  Player 2: PageUp/PageDown/Home/End = up/down/left/right, K = button 1 (shoot), L = button 2 (charge).
  Buttons C-F do nothing in the game.
  Start (1 / 2): puts in a coin and starts. 1+2 together, or Select (I / 9): pause menu.
  In menus: arrows move, A (K) chooses, B (L) goes back, C/D (M/N) page, E (O) preview.
  Quit: hold Start and press D (button 4); or use EXIT in the menu.

SCREEN
  640x480: whole-number 2x.  1280x720: whole-number 3x (black bars at the sides).
  The stock CRT mode (384x224): the picture fills the raster, filtered; widescreen keeps 16:9 inside the 4:3 tube.
  Arcade (4:3) and Widescreen (16:9) are chosen when you press Play.
  Not on this device: the CRT shader presets and the lighting effects (they need Direct3D 12).
  INTHEHUNT_SCALE=integer|fit|stretch (set in the launcher) changes how the picture is placed.

SPEED AND SOUND
  The picture is drawn on a second core, one frame behind the game (about 17 ms more delay), so the game keeps 60 pictures
  a second (the panel really runs at 59.5 Hz and the game follows it). INTHEHUNT_PIPE=0 in the launcher draws on the first core.
  Sound is the original arcade mix (PCM chip and FM chip). The added underwater ambience of the Windows version is off by default
  here because it costs about 3 ms a frame; it is still in the sound options. A "world/native-settings.ini" written by an
  earlier build keeps its old values: delete that file once to get the new defaults.
  INTHEHUNT_PROFILE=1 (set in the launcher of this test build) writes a frame-timing line to inthehunt.log every 120 frames.

FILES IT CREATES
  world/ (imported data), world/native-settings.ini (settings), world/scores-*.dat (high scores), inthehunt.log.
  Delete "world" to import again. An empty file named "nolog" here stops the log.

LICENCE
  The game's code is meathax's; upstream names no licence for it. Third-party licences are in licenses/.
  Built with Linaro GCC 6.3.1 against the device's SDL 2.0.7. In the Hunt (c) 1993 Irem; unofficial port.
