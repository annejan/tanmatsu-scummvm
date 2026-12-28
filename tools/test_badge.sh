#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Puts a test build (make TEST=1) on the badge, and gets the results of a
# scripted run back (components/scummvm/port/autorun.h).
#
#   tools/test_badge.sh upload                the plugins, then the app
#   tools/test_badge.sh script autorun.txt    another script, and no old results
#   tools/test_badge.sh script none           no script: the app opens its list
#   tools/test_badge.sh fetch out/ [script]   results.txt, the logs, the pictures
#                                             (only those of that script)
#   tools/test_badge.sh remove                the app from AppFS
#
# The badge has to be in BadgeLink mode, and claimed when others share it.
# BADGELINK= names a badgelink.sh, BUILD= a build folder.
set -euo pipefail
top=$(cd "$(dirname "$0")/.." && pwd)
badgelink=${BADGELINK:-$top/badgelink/tools/badgelink.sh}
build=${BUILD:-$top/build/tanmatsu-test}
slug=com.annejan.scummvm-test
dir=/sd/scummvm-test

bl() { "$badgelink" "$@"; }

size_on_badge() { bl fs stat "$1" 2>/dev/null | sed -n 's/^Size: *//p'; }

make_dir() {
    # The answer to mkdir can time out although the folder is there after it.
    bl fs stat "$1" >/dev/null 2>&1 || bl fs mkdir "$1" >/dev/null 2>&1 || bl fs stat "$1" >/dev/null
}

# An upload that is cut off leaves a short file and no error: compare sizes.
put() {
    local host=$1 badge=$2 want
    want=$(stat -c %s "$host")
    for _ in 1 2; do
        bl fs upload "$badge" "$host" >/dev/null || true
        if [ "$(size_on_badge "$badge")" = "$want" ]; then
            echo "ok $badge $want"
            return
        fi
    done
    echo "FAILED $badge: $(size_on_badge "$badge") bytes, not $want" >&2
    return 1
}

case ${1:-} in
upload)
    app=$build/application.bin
    pages=$((($(stat -c %s "$app") + 65535) / 65536))
    # "Usage: 5120K / 8128K (63.0%)"
    read -r used total < <(bl appfs usage | sed -n 's/.*Usage: *\([0-9]*\)K *\/ *\([0-9]*\)K.*/\1 \2/p')
    own=$(bl appfs list | awk -F'|' -v s="$slug" '{gsub(/ /, "", $1)} $1 == s {n = 1} END {print n + 0}')
    echo "app: $pages pages; AppFS: $(((total - used) / 64)) of $((total / 64)) pages free, own copy there: $own"
    if [ "$own" = 0 ] && [ $(((total - used) / 64)) -lt "$pages" ]; then
        echo "no room for the app: nothing uploaded" >&2
        exit 1
    fi
    make_dir "$dir"
    make_dir "$dir/engines"
    for f in "$build"/plugins/*.plg; do
        put "$f" "$dir/engines/$(basename "$f")"
    done
    bl appfs upload "$slug" "ScummVM test" 1 "$app" | tail -1
    ;;
script)
    make_dir "$dir"
    old="autorun.next results.txt"
    if [ "$2" = none ]; then old="autorun.next autorun.txt"; else put "$2" "$dir/autorun.txt"; fi
    for f in $old; do
        if [ -n "$(size_on_badge "$dir/$f")" ]; then bl fs delete "$dir/$f"; fi
    done
    ;;
fetch)
    mkdir -p "$2"
    bl fs list "$dir" | grep -oE '(results|log-[0-9]+|stdout-[0-9]+)\.txt|shot-[A-Za-z0-9_-]+\.565' | sort -u |
        while read -r f; do
            if [ -n "${3:-}" ] && [[ $f == shot-* ]]; then
                name=${f#shot-}
                grep -q "shot ${name%.565}\$" "$3" || continue
            fi
            rm -f "$2/$f"
            bl fs download "$dir/$f" "$2/$f" </dev/null >/dev/null && echo "$f"
        done
    if ls "$2"/shot-*.565 >/dev/null 2>&1; then python3 "$top/tools/shot2png.py" "$2"/shot-*.565; fi
    cat "$2/results.txt"
    ;;
remove)
    bl appfs delete "$slug"
    ;;
*)
    sed -n '6,18p' "$0"
    exit 1
    ;;
esac
