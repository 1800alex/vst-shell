#!/usr/bin/env bash
# Break the headers without JUCE on purpose, one way at a time, and check that their unit tests notice. Works on copies in a
# temporary folder. Exits 1 if a broken version passes. Four at a time.
# Usage: tests/modules/mutants.sh CATCH2_SOURCE CATCH2_BUILD      (both under _deps of a build with ST_BUILD_TESTS or juce-gui)
set -uo pipefail
[ $# -eq 2 ] || { sed -n '2,4p' "$0"; exit 2; }
src=$(realpath "$1") bin=$(realpath "$2") root=$(realpath "$(dirname "$0")/../..")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
n=0
one() { # folder, name, module/header, test, text to find, replacement
	mkdir -p "$1"; cp -r "$root/modules/${3%%/*}" "$1/"
	python3 - "$1/$3" "$5" "$6" <<'P' || { echo "SETUP ERROR: $2"; return; }
import sys
p, a, b = sys.argv[1:]
s = open(p).read()
assert s.count(a) == 1, f"{a!r} found {s.count(a)} times"
open(p, "w").write(s.replace(a, b))
P
	g++ -std=c++20 -O1 -pthread -I"$1" -I"$src/src" -I"$bin/generated-includes" "$root/tests/modules/$4" "$bin"/src/libCatch2Main*.a "$bin"/src/libCatch2.a -o "$1/t" 2> "$1/err" \
		|| { echo "SETUP ERROR (doesn't compile): $2: $(head -3 "$1/err")"; return; }
	if timeout 60 "$1/t" > /dev/null 2>&1; then echo "MISSED  $2"; else echo "caught  $2"; fi
}
try() { # name, text to find, replacement (in $header, for $test)
	n=$((n + 1)); one "$tmp/$n" "$1" "$header" "$test" "$2" "$3" >> "$tmp/log" &
	while [ "$(jobs -rp | wc -l)" -ge 4 ]; do wait -n; done
}
header=pedal_ui/ChainOrder.h test=chain_order_test.cpp
try "index out of range not the first order" "index >= 0 && index < (int) all.size() ? index : 0" "index >= 0 ? index % (int) all.size() : 0"
try "moved ignores the slot clamp" "slot = std::clamp (slot, 0, n - 1);" "slot = std::clamp (slot, 0, n);"
try "arrows wrap round at the ends" "return to < 0 || to >= n ? index : moved (n, index, pedal, to);" "return moved (n, index, pedal, (to + n) % n);"
try "names in reverse" "s += (s.empty() ? \"\" : \" > \") + pedals[(size_t) p];" "s = pedals[(size_t) p] + (s.empty() ? \"\" : \" > \") + s;"
try "laid out with no gap" "at += widths[(size_t) p] + gap;" "at += widths[(size_t) p];"
try "drop by left edge, not centre" "left[(size_t) p] + 0.5f * widths[(size_t) p] < x" "left[(size_t) p] < x"
try "marker after the slot" "if (p != pedal && seen++ < slot)" "if (p != pedal && seen++ <= slot)"
header=midi_learn/Bindings.h test=bindings_test.cpp
try "learns all notes off" "cc >= 0 && cc < 120" "cc >= 0 && cc < 128"
try "keeps learning" "waiting.compare_exchange_strong (target, -1)" "true"
try "only the first target moves" "            used = true;" "            return true;"
try "a value is delivered twice" "slots[i].value.exchange (-1)" "slots[i].value.load()"
try "says nothing has moved" "return used;" "return false;"
header=curve_editor/Curve.h test=curve_model_test.cpp
try "shape at the wrong end" "u = u * u * u;" "u = 1 - (1 - u) * (1 - u) * (1 - u);"
try "an end can be removed" "index + 1 >= (int) points.size()" "index >= (int) points.size()"
try "points pass their neighbours" "p.x < points[i + 1].x" "p.x <= 1"
try "an end moves sideways" "if (i > 0 &&" "if ("
try "two points at one place" "it->x > p.x" "it->x >= p.x"
try "no most" "if (points.size() >= maxPoints) return -1;" ""
wait
sort "$tmp/log"
! grep -qE '^(MISSED|SETUP)' "$tmp/log"
