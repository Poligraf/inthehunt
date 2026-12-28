# In the Hunt for the Pandory DX

Port of https://github.com/meathax/inthehunt (Windows native; imports the user's own MAME ROM at run time).
Branch `pandorydx` of Poligraf/inthehunt, on top of upstream tag v0.9.23.

## What is here
* `shim/windows.h`, `shim/bcrypt.h`, `shim/io.h`: the Win32 subset the shared sources use, on POSIX (files, time,
  threads, events, SHA-1/SHA-256). The upstream game sources compile with a few `#ifdef _WIN32` guards only.
* `world_window_sdl.c`: window, picture (one streaming texture, the GPU scales), cabinet keys, DRM vblank wait.
* `pandory_keys.h`: the key map and Start/coin/chord filter as pure functions (`tests/keys_test.sh`, with mutants).
* `world_audio_output_sdl.c`: SDL callback audio (S16, 48 kHz, retry, then without AUDIODEV).
* `world_setup_pandory.c`: first-run import from `inthunt.zip` beside the game; `--import-rom <archive>` imports from a PC.
* `world_gpu_none.c`: the Direct3D 12 view does not exist here (CRT presets, light transport answer "not available").

## Speed (measured on the cabinet, 2026-12-28; `profile:` line, `INTHEHUNT_PROFILE=1`)
Per frame, first build: logic 16-25 ms, scene renderer 20-26 ms, present 3 ms = 16 fps. Now 59.6 fps (display-locked), 0 late frames in 120.
* effects off = the plain arcade picture (`plain_picture()` in `world_native.c`), no scene renderer;
* `world_video.c`: playfield and sprites drawn in 8-pixel runs with a bit-spread table (30 -> 6 ms; `tests/video_equiv_test.sh`
  compares it with upstream's code on random data, plus six or more mutants, also run on ARM under qemu);
* FM resampler: the 64-bit division by a double division, exact (`tests/ym_divide_test.c`);
* sound: the original arcade mix by default (the added ambience was 2.5 ms plus 1 ms in the PCM chip);
* the drawing runs on a worker thread, one frame behind (`pipe_*` in `world_native.c`); `INTHEHUNT_PIPE=0` turns it off,
  `INTHEHUNT_PIPE_CHECK=1` redraws every frame on the main thread and compares (3352 frames on the cabinet, 0 mismatches).
* PGO (`pgo.sh gen|collect|use`, trained on the cabinet): no gain measured (FM 5.3 -> 5.8 ms, drawing 6.1 -> 6.1 ms): not used.

## Build (Linaro GCC 6.3.1, device's SDL 2.0.7)
    sh ports/pandory/build.sh            # device build into build/pandory, SDK default /opt/pandorydx
    sh ports/pandory/package.sh          # zip in dist/
Host build for tests: `cmake -S ports/pandory -B build/host -G Ninja -DINTHEHUNT_HOST=ON -DINTHEHUNT_TEST=ON`.
Test switches (host test build only): `INTHEHUNT_WINDOW=WxH`, `INTHEHUNT_SHOT=file.bmp INTHEHUNT_SHOT_FRAME=n`,
`INTHEHUNT_TEST_KEYS="ms:scancode:d;ms:scancode:u"`, `INTHEHUNT_TEST_LOG=1`, `INTHEHUNT_DATA=<folder>`.
Always: `INTHEHUNT_SCALE=integer|fit|stretch`, `INTHEHUNT_VBLANK=0`, `INTHEHUNT_NO_CRASH_NOTE=1`.
