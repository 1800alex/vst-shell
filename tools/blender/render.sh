#!/usr/bin/env bash
# Render kit items with several Blender processes side by side (small frames don't fill all cores).
#   tools/blender/render.sh OUT_DIR [item ...] [-- render.py options]
# JOBS (default 5) processes with THREADS (default 4) threads each. No items = all of them.
set -euo pipefail
cd "$(dirname "$0")/../.."
BLENDER=${BLENDER:-.tools/blender/blender}
OUT=$1; shift
names=(); while (($#)) && [[ $1 != -- ]]; do names+=("$1"); shift; done
(($#)) && shift
((${#names[@]})) || mapfile -t names < <(grep -A1 '^@item' tools/blender/items.py | sed -n 's/^def \([a-z_]*\).*/\1/p')
mkdir -p "$OUT" build-blender/logs
export BLENDER OUT THREADS=${THREADS:-4}
one() {
  local log=build-blender/logs/$1.log
  if "$BLENDER" -b --factory-startup --python-exit-code 1 -P tools/blender/render.py -- --out "$OUT" --item "$1" --threads "$THREADS" "${@:2}" >"$log" 2>&1
  then grep '^DONE' "$log"; else echo "FAILED $1 ($log)"; grep -B2 -A12 Traceback "$log" | tail -25; return 1; fi
}
export -f one
printf '%s\n' "${names[@]}" | xargs -P "${JOBS:-5}" -I{} bash -c 'one "$@"' _ {} "$@"
