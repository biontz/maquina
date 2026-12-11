#!/bin/sh
# dpf_patches.sh <dpf dir> <patch>... - apply the local DPF fixes (patches/dpf/*.patch,
# in the order given) that are not applied yet; the ones already in are skipped.
#
# A patch counts as applied when it reverses cleanly once every later patch has
# been reversed: later patches may change the same lines (0003 / 0004 over 0002),
# so "git apply --reverse --check" on the patch alone is not enough. The reversing
# is done on a scratch copy of the files the patches touch, never on DPF itself.
# SPDX-License-Identifier: GPL-3.0-only
set -e
dpf=$(cd "$1" && pwd); shift
[ $# -gt 0 ] || exit 0
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# the scratch copy: every file a patch touches that exists in DPF now
for p in "$@"; do
    sed -n 's|^+++ [a-z]/||p; s|^--- [a-z]/||p' "$p"  # a/ b/, i/ w/ ... (diff.mnemonicPrefix)
done | sort -u | while read -r f; do
    if [ -f "$dpf/$f" ]; then mkdir -p "$tmp/tree/$(dirname "$f")"; cp "$dpf/$f" "$tmp/tree/$f"; fi
done
mkdir -p "$tmp/tree"

# newest first: reverse each one that reverses on the scratch copy (= applied)
applied=" "
for p in $(printf '%s\n' "$@" | sort -r); do
    if (cd "$tmp/tree" && GIT_DIR=/nonexistent git apply --reverse "$p" 2>/dev/null); then
        applied="$applied$(basename "$p") "
    fi
done

# oldest first: apply the others
for p in "$@"; do
    n=$(basename "$p")
    case "$applied" in *" $n "*) continue ;; esac
    echo "Applying DPF patch $n"
    git -C "$dpf" apply "$p" || { echo "dpf_patches: $n neither applies nor is applied (DPF changed?)" >&2; exit 1; }
done
