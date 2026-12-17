#!/bin/bash
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

set -euo pipefail
[[ $EUID != 0 ]]
build=$1 prefix=$2 app=$3 plugin=$4 launcher=$5 helper=$6 config=$7
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
export DESTDIR="$scratch/stage"
mkdir "$DESTDIR" "$scratch/sibling"
for path in "$app" "$plugin" "$launcher" "$helper"; do
    [[ "$path" = /* && "$path" != *'/../'* ]]
done
uninstall() { cmake -P "$build/cmake/uninstall.cmake"; }
refuse() {
    if "$@"; then echo "Unexpected success: $*" >&2; exit 1; fi
}
# Use a component manifest so testing a user build preserves its install manifest.
refuse cmake --install "$build" --component Unspecified --prefix "$scratch/other"
[[ -z $(ls -A "$DESTDIR") && ! -e "$scratch/other" ]]
cmake --install "$build" --component Unspecified
targets=("$DESTDIR$app" "$DESTDIR$plugin" "$DESTDIR$launcher" "$DESTDIR$helper")
intact() {
    for t in "${targets[@]}"; do [[ -f $t && ! -L $t ]]; done
}
intact
[[ $(stat -c %a "$DESTDIR$helper") = 755 ]]
if [[ $config = Release ]]; then
    dynamic=$(LC_ALL=C readelf -d "$DESTDIR$helper")
    [[ "$dynamic" != *RPATH* && "$dynamic" != *RUNPATH* && "$dynamic" = *NEEDED* ]]
    while read -r dep; do
        case $dep in
            libc.so.6|libm.so.6|libstdc++.so.6|libgcc_s.so.1) ;;
            *) echo "Unexpected dependency $dep" >&2; exit 1 ;;
        esac
    done < <(sed -n '/NEEDED/s/.*\[\(.*\)\].*/\1/p' <<<"$dynamic")
fi
# Poison a copy of the generated script with a path outside the configured prefix.
echo keep >"$DESTDIR/outside"
if [[ $prefix != / ]]; then
    sed "s|\\[==\\[$helper\\]==\\]|[==[/outside]==]|g" "$build/cmake/uninstall.cmake" >"$scratch/bad.cmake"
    refuse cmake -P "$scratch/bad.cmake"
    intact
fi
dir=$(dirname "$DESTDIR$helper")
mv "$dir" "$scratch/original"
echo keep >"$scratch/sibling/$(basename "$helper")"
ln -s "$scratch/sibling" "$dir"
refuse uninstall
[[ $(cat "$scratch/sibling/$(basename "$helper")") = keep ]]
unlink "$dir"
mv "$scratch/original" "$dir"
intact
# A later target with an unwritable parent must leave the earlier files too.
mode=$(stat -c %a "$dir")
chmod a-w "$dir"
refuse uninstall
chmod "$mode" "$dir"
intact
mv "$DESTDIR$helper" "$scratch/original-helper"
mkfifo "$DESTDIR$helper"
refuse uninstall
[[ -p $DESTDIR$helper ]]
unlink "$DESTDIR$helper"
ln -s "$scratch/missing" "$DESTDIR$helper"
refuse uninstall
[[ -L $DESTDIR$helper ]]
unlink "$DESTDIR$helper"
mv "$scratch/original-helper" "$DESTDIR$helper"
intact
pluginDir=$(dirname "$DESTDIR$plugin")
touch "$pluginDir/.keep"
mkdir -p "$DESTDIR/etc/udev/rules.d"
rule="$DESTDIR/etc/udev/rules.d/90-platinum-task-manager-rapl.rules"
echo keep >"$rule"
uninstall
for path in "${targets[@]}"; do [[ ! -e $path ]]; done
[[ $(cat "$DESTDIR/outside") = keep && $(cat "$rule") = keep && -f $pluginDir/.keep ]]
unlink "$pluginDir/.keep"
uninstall
[[ ! -d $pluginDir ]]
