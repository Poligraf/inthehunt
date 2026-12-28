#!/bin/sh
# In the Hunt launcher for Pandory DX. Lives in <card>/roms_pandory/scripts/; the game is in <card>/pandory/inthehunt/.
# Put your MAME archive inthunt.zip in <card>/pandory/inthehunt/ (see README.txt there); the first start imports it.
# Logs to inthehunt.log in the game folder; an empty file named "nolog" there stops that.
BIN_NAME="InTheHunt"
GAME_DIR=""
for DIR in \
    "/media/usb0/pandory/inthehunt" \
    "/media/sdcard/pandory/inthehunt" \
    "/mnt/sdcard/pandory/inthehunt" \
    "/media/mmcblk1p1/pandory/inthehunt"
do
    if [ -x "${DIR}/${BIN_NAME}" ]; then GAME_DIR="$DIR"; break; fi
done
if [ -z "$GAME_DIR" ]; then echo "ERROR: Could not find ${BIN_NAME}" >&2; exit 1; fi
cd "$GAME_DIR" || exit 1
for GOV in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    echo performance > "$GOV" 2>/dev/null
done
LOG="${GAME_DIR}/inthehunt.log"
[ -e "${GAME_DIR}/nolog" ] && LOG=/dev/null
echo "governor: $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null)" > "$LOG"
echo "stack limit: $(ulimit -s), $(grep -E 'MemFree' /proc/meminfo 2>/dev/null | head -1)" >> "$LOG"
# Sound: the stock sound setup, then the stock card (SDL's "default" can be busy).
[ -x /usr/bin/av_config_hp.sh ] && /usr/bin/av_config_hp.sh --set-playback internal >/dev/null 2>&1
amixer cset name='Playback Path' 'HP' >/dev/null 2>&1
AUDIODEV=internal; export AUDIODEV
HOLD=""; for P in $(fuser /dev/snd/pcmC*p 2>/dev/null); do case "$P" in *[!0-9]*) continue;; esac; HOLD="$HOLD $P($(cat /proc/$P/comm 2>/dev/null))"; done
echo "audio: /tmp/alsa_device.cfg = $(cat /tmp/alsa_device.cfg 2>/dev/null), AUDIODEV=$AUDIODEV, card held by:${HOLD:- nobody}" >> "$LOG"
echo "volume: mixer at $(amixer cget name='Master Playback Volume' 2>/dev/null | sed -n 's/.*: values=//p')" >> "$LOG"
# INTHEHUNT_SCALE=integer|fit|stretch overrides the picture scale (default: whole-number, else fit; the 384x224 CRT mode fills the raster).
# INTHEHUNT_VBLANK=0 paces by timer instead of the display's refresh.
# INTHEHUNT_PROFILE=1 logs the frame timing every 120 frames (test builds; remove it for a release).
HOME="$GAME_DIR" INTHEHUNT_PROFILE=1 ./"$BIN_NAME" "$@" >> "$LOG" 2>&1
EXIT_CODE=$?
echo "${BIN_NAME} exit code: $EXIT_CODE (128 + n: killed by signal n)" >> "$LOG"
exit "$EXIT_CODE"
