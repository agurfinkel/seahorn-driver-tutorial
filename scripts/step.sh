#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
# Run one verification step and print its verdict.
#
#   scripts/step.sh NAME EXPECTED sea-command args...
#
# Runs "$SEA sea-command args..." in examples/, under a memory limit, logs
# everything to build/NAME.log and prints one line:
#   NAME  VERDICT  (expected EXPECTED)  TIME
# Exits 1 if the verdict differs from EXPECTED.
set -u
name=$1
expected=$2
shift 2
: "${SEA:=sea}"
: "${SEA_ULIMIT_KB:=16000000}"
: "${SEA_TIMEOUT:=300}"
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$root/build"
log="$root/build/$name.log"
start=$(date +%s.%N)
(
	ulimit -v "$SEA_ULIMIT_KB"
	cd "$root/examples" && timeout "$SEA_TIMEOUT" "$SEA" "$@"
) >"$log" 2>&1
end=$(date +%s.%N)
verdict=$(grep -E '^(sat|unsat)$' "$log" | tail -n 1)
[ -n "$verdict" ] || verdict=unknown
secs=$(echo "$end - $start" | bc)
if [ "$verdict" = "$expected" ]; then mark=ok; else mark=MISMATCH; fi
printf '%-16s %-7s (expected %-5s) %6.1f s  %s\n' "$name" "$verdict" \
	"$expected" "$secs" "$mark"
[ "$verdict" = "$expected" ]
