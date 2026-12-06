#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

scratch=$(mktemp -d)
preview_pid=
cleanup() {
    if [ -n "$preview_pid" ]; then
        if [ -s "$scratch/child-pid" ]; then
            kill -TERM -- "$(cat "$scratch/child-pid")" 2>/dev/null || true
        fi
        kill -TERM -- "$preview_pid" 2>/dev/null || true
        wait "$preview_pid" 2>/dev/null || true
    fi
    for f in "$scratch"/service-pid "$scratch"/late-pid; do
        [ -s "$f" ] && kill -TERM -- "$(cat "$f")" 2>/dev/null || true
    done
    rm -rf -- "$scratch"
}
trap cleanup EXIT
fail() { echo "$1" >&2; exit 1; }

mkdir -p "$scratch/bin" "$scratch/runtime" "$scratch/checkout/tools"
preview=$scratch/checkout/tools/preview-plasma.sh
install -m 700 -- "$1" "$preview"
binary="$scratch/custom | binary"
ln -s "$(type -P true)" "$binary"
export PTM_TEST_ROOT=$scratch PTM_REAL_SETSID=$(command -v setsid)
export PATH="$scratch/bin:$PATH" XDG_RUNTIME_DIR="$scratch/runtime" WAYLAND_DISPLAY=fixture
unset PTM_PREVIEW_INNER

cat >"$scratch/bin/dbus-run-session" <<'MOCK'
#!/bin/bash
[ "$1" = -- ] || exit 2
shift
case "${PTM_MOCK_SERVICE:-}" in
    normal)
        # A bus-activated service that outlives the session (#25, #26).
        sleep 300 &
        printf '%s\n' "$!" >"$PTM_TEST_ROOT/service-pid"
        ;;
    late)
        # A service activated while the session shuts down: it starts after
        # the first TERM reached the group (#27).
        trap 'sleep 300 & printf "%s\n" "$!" >"$PTM_TEST_ROOT/late-pid"; sleep 0.2; exit 143' TERM
        : >"$PTM_TEST_ROOT/ready"
        while :; do sleep 0.05; done
        ;;
esac
exec "$@"
MOCK
cat >"$scratch/bin/kwin_wayland" <<'MOCK'
#!/bin/bash
printf '%s\n' "$@" >"$PTM_TEST_ROOT/kwin-args"
exit 1
MOCK
cat >"$scratch/bin/setsid" <<'MOCK'
#!/bin/bash
if [ "${PTM_DELAY_SETSID:-}" = 1 ]; then
    printf '%s\n' "$$" >"$PTM_TEST_ROOT/child-pid"
    exec sleep 30
fi
exec "$PTM_REAL_SETSID" "$@"
MOCK
chmod +x "$scratch"/bin/*

# Verify the inner preflight reaches KWin from a checkout with no build.
status=0
"$preview" --binary "$binary" --size 840x640 2>"$scratch/outer.log" || status=$?
[ "$status" = 1 ] || fail "Expected the mock KWin startup failure"
[ -f "$scratch/kwin-args" ] || fail "The explicit binary did not reach nested KWin"
[[ $(cat "$scratch/kwin-args") == *$'--width\n840\n--height\n640\n'* ]] || fail "Preview size was lost"
logs=("$XDG_RUNTIME_DIR"/ptm-preview-log.*)
(("${#logs[@]}" == 1)) && [[ -f ${logs[0]} ]] || fail "Failed preview did not retain its log"
rm -- "${logs[0]}"

# Pause the child before setsid establishes a separate process group.
PTM_DELAY_SETSID=1 "$preview" --binary "$binary" &
preview_pid=$!
for _ in {1..100}; do
    [ -s "$scratch/child-pid" ] && break
    sleep 0.02
done
[ -s "$scratch/child-pid" ] || fail "Preview did not reach setsid"
kill -TERM -- "$preview_pid"
for _ in {1..100}; do
    kill -0 "$preview_pid" 2>/dev/null || break
    sleep 0.02
done
kill -0 "$preview_pid" 2>/dev/null && fail "Preview hung on TERM before setsid"
status=0
wait "$preview_pid" || status=$?
preview_pid=
[ "$status" = 143 ] || fail "Expected exit 143 after TERM, got $status"
child_pid=$(cat "$scratch/child-pid")
kill -0 "$child_pid" 2>/dev/null && fail "Preview left its pre-setsid child running"
if compgen -G "$XDG_RUNTIME_DIR/ptm-preview*" >/dev/null; then
    fail "Interrupted preview left temporary files"
fi

alive() { [ -s "$1" ] && kill -0 "$(cat "$1")" 2>/dev/null; }

# #26: a service left by the private bus is stopped after a normal exit.
status=0
PTM_MOCK_SERVICE=normal "$preview" --binary "$binary" 2>/dev/null || status=$?
[ "$status" = 1 ] || fail "Expected the mock KWin startup failure, got $status"
[ -s "$scratch/service-pid" ] || fail "Mock service did not start"
for _ in {1..50}; do alive "$scratch/service-pid" || break; sleep 0.02; done
alive "$scratch/service-pid" && fail "Bus service survived a normal preview exit (#25)"
rm -f -- "$XDG_RUNTIME_DIR"/ptm-preview-log.*

# #27: a service that joins during TERM shutdown is stopped too.
PTM_MOCK_SERVICE=late "$preview" --binary "$binary" &
preview_pid=$!
for _ in {1..100}; do [ -e "$scratch/ready" ] && break; sleep 0.02; done
[ -e "$scratch/ready" ] || fail "Mock session did not start"
kill -TERM -- "$preview_pid"
status=0
wait "$preview_pid" || status=$?
preview_pid=
[ "$status" = 143 ] || fail "Expected exit 143 after TERM, got $status"
[ -s "$scratch/late-pid" ] || fail "Late mock service did not start"
for _ in {1..50}; do alive "$scratch/late-pid" || break; sleep 0.02; done
alive "$scratch/late-pid" && fail "Service activated during shutdown survived TERM (#27)"
if compgen -G "$XDG_RUNTIME_DIR/ptm-preview*" >/dev/null; then
    fail "TERM during shutdown left temporary files"
fi
