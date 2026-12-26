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

## Build (Linaro GCC 6.3.1, device's SDL 2.0.7)
    sh ports/pandory/build.sh            # device build into build/pandory, SDK default /opt/pandorydx
    sh ports/pandory/package.sh          # zip in dist/
Host build for tests: `cmake -S ports/pandory -B build/host -G Ninja -DINTHEHUNT_HOST=ON -DINTHEHUNT_TEST=ON`.
Test switches (host test build only): `INTHEHUNT_WINDOW=WxH`, `INTHEHUNT_SHOT=file.bmp INTHEHUNT_SHOT_FRAME=n`,
`INTHEHUNT_TEST_KEYS="ms:scancode:d;ms:scancode:u"`, `INTHEHUNT_TEST_LOG=1`, `INTHEHUNT_DATA=<folder>`.
Always: `INTHEHUNT_SCALE=integer|fit|stretch`, `INTHEHUNT_VBLANK=0`, `INTHEHUNT_NO_CRASH_NOTE=1`.
