#!/usr/bin/env bash
# Runs one PS3 program (a PSL1GHT .self) in RPCS3 without a screen, and prints what it wrote to the TTY.
#   bash tools/rpcs3-run.sh <program.self> [seconds]      seconds defaults to 60
# RPCS3 is $RPCS3 when set, else ${RPCS3_PREFIX:-/opt}/rpcs3/AppRun (see tools/rpcs3-setup.sh). RPCS3_KEEP=1 keeps
# the run's folder and prints its path. Each run gets a fresh config and cache folder, so nothing carries over.
# Ends with one line: rpcs3: ok | rpcs3: timeout (exit 124) | rpcs3: crashed (exit 4: the time ran out, and RPCS3's log
# has a fatal line) | rpcs3: firmware missing (exit 3) | rpcs3: failed (exit <n>) (exit <n>). Missing RPCS3 or program:
# exit 2. The guest's own exit status is not passed on by RPCS3, so a test must show its result in its TTY output. HUP,
# INT and TERM end RPCS3 too, with exit 129, 130 and 143. See docs/rpcs3.md.
set -u

die() { echo "rpcs3-run: $*" >&2; exit 2; }

[ $# -ge 1 ] && [ $# -le 2 ] || die "usage: rpcs3-run.sh <program.self> [seconds]"
prog=$1
secs=${2:-60}
case "$secs" in '' | *[!0-9]*) die "seconds must be a whole number of 1 or more, not '$secs'" ;; esac
[ "$secs" -ge 1 ] || die "seconds must be 1 or more (timeout treats 0 as no limit), not '$secs'"
rpcs3=${RPCS3:-${RPCS3_PREFIX:-/opt}/rpcs3/AppRun}
[ -x "$rpcs3" ] || die "RPCS3 not found at $rpcs3; run: bash tools/rpcs3-setup.sh"
[ -f "$prog" ] || die "program not found: $prog"
prog=$(cd "$(dirname "$prog")" && pwd -P)/$(basename "$prog")

dir=$(mktemp -d /var/tmp/rpcs3-run.XXXXXX) && [ -n "$dir" ] && [ -d "$dir" ] || die "cannot make a run folder under /var/tmp"
keep() { [ "${RPCS3_KEEP:-}" = 1 ]; }
# Only in this process: bash starts a program in a copy of itself, and a TERM that finds the copy before it has become the
# program makes it run this trap too. [[ ]] and not [ ]: in the copy the first plain command would end with a message and 127.
trap '[[ $BASHPID != $$ ]] || keep || rm -rf "$dir"' EXIT
mkdir -p "$dir/config/rpcs3" "$dir/cache"

# The config: every firmware library RPCS3 can replace with its own version (HLE) is forced to HLE, so the
# firmware files are not needed. The names are the entries with value 0 of g_prx_list in rpcs3/Emu/Cell/lv2/sys_prx.cpp
# at RPCS3 commit 5a56107830e2331ec1907661adea9be0ec016ac5 (the commit of the build tools/rpcs3-setup.sh installs).
# The Null renderers draw and play nothing; the process exits when the guest does.
{
  echo "Core:"
  echo "  Libraries Control:"
  for lib in \
    libaacenc.sprx \
    libaacenc_spurs.sprx \
    libac3dec.sprx \
    libac3dec2.sprx \
    libad_async.sprx \
    libad_billboard_util.sprx \
    libad_core.sprx \
    libadec2.sprx \
    libadec_internal.sprx \
    libapostsrc_mini.sprx \
    libasfparser2_astd.sprx \
    libat3dec.sprx \
    libat3multidec.sprx \
    libatrac3multi.sprx \
    libatrac3plus.sprx \
    libatxdec2.sprx \
    libavcdec.sprx \
    libavcenc.sprx \
    libavcenc_small.sprx \
    libavchatjpgdec.sprx \
    libbeisobmf.sprx \
    libbemp2sys.sprx \
    libcelp8dec.sprx \
    libcelp8enc.sprx \
    libcelpdec.sprx \
    libcelpenc.sprx \
    libddpdec.sprx \
    libdivxdec.sprx \
    libdtslbrdec.sprx \
    libfiber.sprx \
    libfont.sprx \
    libfontFT.sprx \
    libfreetype.sprx \
    libfreetypeTT.sprx \
    libfs.sprx \
    libfs_155.sprx \
    libgcm_sys.sprx \
    libgifdec.sprx \
    libhttp.sprx \
    libjpgdec.sprx \
    libjpgenc.sprx \
    libkey2char.sprx \
    libl10n.sprx \
    liblv2.sprx \
    liblv2coredump.sprx \
    liblv2dbg_for_cex.sprx \
    libm2bcdec.sprx \
    libm4aacdec.sprx \
    libm4aacdec2ch.sprx \
    libm4hdenc.sprx \
    libm4venc.sprx \
    libmp3dec.sprx \
    libmp4.sprx \
    libmpl1dec.sprx \
    libmvcdec.sprx \
    libnet.sprx \
    libpngdec.sprx \
    libpngenc.sprx \
    libresc.sprx \
    librudp.sprx \
    libsail.sprx \
    libsail_avi.sprx \
    libsail_rec.sprx \
    libsjvtd.sprx \
    libsmvd2.sprx \
    libsmvd4.sprx \
    libspurs_jq.sprx \
    libsre.sprx \
    libssl.sprx \
    libsvc1d.sprx \
    libsync2.sprx \
    libusbd.sprx \
    libusbpspcm.sprx \
    libvpost.sprx \
    libvpost2.sprx \
    libwmadec.sprx \
    ; do
    echo "    - $lib:hle"
  done
  echo "Video:"
  echo "  Renderer: \"Null\""
  echo "Audio:"
  echo "  Renderer: \"Null\""
  echo "Miscellaneous:"
  echo "  Exit RPCS3 when process finishes: true"
} > "$dir/config/rpcs3/config.yml"

rc=0
ended=
# On a signal, end RPCS3 too: timeout passes TERM on, and 5 seconds later KILL. $! is set together with the start. Again
# until it is gone, since a TERM that comes before the new process has become timeout can be lost. Then KILL to timeout's
# process group: a TERM that comes when timeout has just started RPCS3 ends timeout alone.
stop() { # <exit code>
  trap '' HUP INT TERM
  if [ -z "$ended" ] && [ -n "${!-}" ]; then while kill -TERM "$!"; do sleep 0.2; done; wait "$!"; kill -KILL -- "-$!"; fi 2> /dev/null
  exit "$1"
}
trap 'stop 129' HUP
trap 'stop 130' INT
trap 'stop 143' TERM
# timeout -v says in rpcs3.out that it sent the signal. What RPCS3 prints goes to emulator.out.
env XDG_CONFIG_HOME="$dir/config" XDG_CACHE_HOME="$dir/cache" QT_QPA_PLATFORM=offscreen LC_ALL=C.UTF-8 \
  timeout -vk 5 "$secs" bash -c 'exec "$@" > "$0" 2>&1' "$dir/emulator.out" "$rpcs3" --headless "$prog" < /dev/null > "$dir/rpcs3.out" 2>&1 &
wait "$!" || rc=$?
ended=1

echo "--- TTY ---"
# The end marker must be on its own line: add a newline when the guest's last line has none, and say so after the marker.
# A guest line equal to a marker is not supported.
added=
tty=$dir/cache/rpcs3/TTY.log
if [ -f "$tty" ]; then
  cat "$tty"
  if [ -s "$tty" ] && [ -n "$(tail -c 1 "$tty")" ]; then echo; added=1; fi
fi
echo "--- end TTY ---"
[ -z "$added" ] || echo "--- the last newline was added ---"

# The fatal lines of RPCS3's log. A guest that crashes stands still and does not end RPCS3, see docs/rpcs3.md.
fatal() { grep -a '^·F ' "$dir/cache/rpcs3/RPCS3.log" 2> /dev/null; }
if [ "$rc" = 0 ]; then
  result="rpcs3: ok"
  code=0
elif { [ "$rc" = 124 ] || [ "$rc" = 137 ]; } && grep -q 'sending signal' "$dir/rpcs3.out"; then
  result="rpcs3: timeout"
  code=124
  if fatal > "$dir/fatal"; then
    result="rpcs3: crashed"
    code=4
    echo "--- RPCS3's log ---"
    head -n 5 "$dir/fatal"
  fi
elif grep -q 'Firmware is missing' "$dir/emulator.out"; then
  result="rpcs3: firmware missing"
  code=3
else
  result="rpcs3: failed (exit $rc)"
  code=$rc
fi
if [ "$code" != 0 ]; then
  echo "--- last 20 lines of RPCS3's output ---"
  tail -n 20 "$dir/emulator.out"
fi
if keep; then echo "rpcs3: run folder kept: $dir"; fi
echo "$result"
exit "$code"
