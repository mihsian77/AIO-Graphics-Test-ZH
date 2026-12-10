#!/usr/bin/env bash
# Starts the built exe under Wine on a virtual X server and waits for the app's own
# "first frame: presented OK" diagnostic. Exits 0 only when that line shows up.
#
# usage: wine_smoke.sh <exe> [outdir]
# env:   WINEPREFIX (default $HOME/.wine-smoke), SMOKE_TIMEOUT seconds (default 60),
#        WINE_BIN to point at a wine build outside PATH,
#        DISPLAY must point at a running X server
set -uo pipefail

EXE=${1:-}
OUT=${2:-ui-smoke-out}
if [ -z "$EXE" ] || [ ! -f "$EXE" ]; then
    echo "usage: $0 <exe> [outdir]" >&2
    exit 2
fi

mkdir -p "$OUT"
export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-smoke}
export WINEDEBUG=${WINEDEBUG:--all}
export LIBGL_ALWAYS_SOFTWARE=${LIBGL_ALWAYS_SOFTWARE:-1}

WINE=${WINE_BIN:-$(command -v wine64 || command -v wine)}
if [ -z "$WINE" ]; then
    echo "SMOKE_FAIL: wine not found" >&2
    exit 3
fi
echo "wine:    $WINE ($("$WINE" --version 2>&1 | head -1))"
echo "prefix:  $WINEPREFIX"
echo "display: ${DISPLAY:-<unset>}"

# A fresh prefix has no drive_c yet; the first run needs the registry and C: tree.
if [ ! -d "$WINEPREFIX/drive_c" ]; then
    echo "initialising prefix (first run, can take a minute)..."
    WINEBOOT=$(dirname "$WINE")/wineboot
    [ -x "$WINEBOOT" ] || WINEBOOT=$(command -v wineboot || true)
    if [ -n "$WINEBOOT" ]; then
        "$WINEBOOT" -u >"$OUT/wineboot.log" 2>&1 || true
    else
        echo "wineboot not found; letting the first run create the prefix"
    fi
    if grep -q "could not load kernel32" "$OUT/wineboot.log" 2>/dev/null; then
        echo "prefix init failed to load kernel32; wine loader layout:"
        ls -d "$(dirname "$WINE")/../lib/wine/"*-windows 2>/dev/null || true
        ls "$(dirname "$WINE")/../lib/wine/"*/kernel32.dll 2>/dev/null || true
    fi
    sleep 8
fi

LOG="$OUT/app.log"
: >"$LOG"
"$WINE" "$EXE" --imgui >"$LOG" 2>&1 &
APP=$!

ok=0
limit=${SMOKE_TIMEOUT:-60}
for _ in $(seq 1 "$limit"); do
    sleep 1
    if grep -q "first frame: presented OK" "$LOG"; then
        ok=1
        break
    fi
    if ! kill -0 "$APP" 2>/dev/null; then
        echo "app exited before reporting a first frame"
        break
    fi
done

# Grab the root window while the app is still up.
if command -v import >/dev/null 2>&1; then
    import -window root "$OUT/shot.png" 2>/dev/null || true
elif command -v xwd >/dev/null 2>&1 && command -v convert >/dev/null 2>&1; then
    xwd -root -silent 2>/dev/null | convert xwd:- "$OUT/shot.png" 2>/dev/null || true
fi

kill "$APP" 2>/dev/null || true
wait "$APP" 2>/dev/null || true

echo "--- app log (last 20 lines)"
tail -20 "$LOG" 2>/dev/null || true

if [ "$ok" = 1 ]; then
    echo "SMOKE_PASS: first frame presented"
    exit 0
fi
echo "SMOKE_FAIL: no 'first frame: presented OK' within ${limit}s"
exit 1
