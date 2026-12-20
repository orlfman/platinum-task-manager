#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
# Idle CPU of a Platinum Task Manager build: whole process and per thread,
# user vs kernel time, with the window open and sampling (offscreen).
#
#   tools/idle-cpu.sh <binary> [seconds=60] [cpu=2]
#
# The instance gets its own WAYLAND_DISPLAY, so its single-instance D-Bus name
# never collides with the user's running copy (docs/PERFORMANCE.md), and it is
# killed on exit whatever happens. Run builds one after another or side by
# side on different P-cores, in the same session, and swap cores once.
set -u
bin=$1
secs=${2:-60}
cpu=${3:-2}
tag=ptm-idle-$$-$cpu

config=$(mktemp -d) || exit 1
XDG_CONFIG_HOME="$config" WAYLAND_DISPLAY=$tag QT_QPA_PLATFORM=offscreen taskset -c "$cpu" "$bin" >/dev/null 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null; wait $pid 2>/dev/null; rm -rf -- "$config"' EXIT

# utime and stime (stat fields 14 and 15). Parse after the last ')': thread
# names such as "Thread (pooled)" contain spaces and shift naive splits.
times() { local s; s=$(<"$1") || return 1; s=${s##*) }; read -r -a f <<<"$s"; echo "${f[11]} ${f[12]}"; }
switches() { awk '/^(voluntary|nonvoluntary)_ctxt_switches:/ { total += $2 } END { print total + 0 }' "$1"; }

sleep 5
kill -0 "$pid" 2>/dev/null || { echo "instance exited early (D-Bus hand-off or crash)" >&2; exit 1; }
tck=$(getconf CLK_TCK)
declare -A base names switch_base
for t in /proc/$pid/task/*; do
    base[${t##*/}]=$(times "$t/stat")
    names[${t##*/}]=$(<"$t/comm")
    switch_base[${t##*/}]=$(switches "$t/status")
done
read -r pu0 ps0 <<<"$(times /proc/$pid/stat)"
read -r load0 _ < /proc/loadavg
sleep "$secs"
read -r pu1 ps1 <<<"$(times /proc/$pid/stat)"
read -r load1 _ < /proc/loadavg

pct() { awk -v t="$1" -v k="$tck" -v n="$secs" 'BEGIN { printf "%5.2f%%", 100 * t / k / n }'; }
printf '%-20s user %s  sys %s\n' "process" "$(pct $((pu1 - pu0)))" "$(pct $((ps1 - ps0)))"
for t in /proc/$pid/task/*; do
    id=${t##*/}
    read -r u1 s1 <<<"$(times "$t/stat")"
    read -r u0 s0 <<<"${base[$id]:-0 0}"
    switched=$(switches "$t/status")
    printf '  %-18s user %s  sys %s  switches %d\n' "${names[$id]:-$(<"$t/comm")}" "$(pct $((u1 - u0)))" "$(pct $((s1 - s0)))" "$((switched - ${switch_base[$id]:-0}))"
done
awk '/^(Rss|Pss|Pss_Anon|Pss_File):/ { print $1, $2, $3 }' /proc/$pid/smaps_rollup
echo "Load $load0 -> $load1; processes on system: $(ls /proc | grep -c '^[0-9]')"
