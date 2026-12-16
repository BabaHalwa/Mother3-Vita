#!/usr/bin/env bash
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
engine="$root/audit-src/mstan-hybrid"
revision=d9c51c42d696b36479aedd242ed6f15dc48a5ff1
if [[ ! -d "$engine/.git" ]]; then
    git clone https://github.com/mstan/gbarecomp.git "$engine"
    git -C "$engine" checkout "$revision"
fi
test "$(git -C "$engine" rev-parse HEAD)" = "$revision"
git -C "$engine" submodule update --init --jobs 2 -- external/arm-recomp-core \
    external/rbengine external/recomp-net external/shared-cores
patch="$root/modern/vita-picture.patch"
if git -C "$engine" apply --check "$patch"; then
    git -C "$engine" apply "$patch"
else
    git -C "$engine" apply --reverse --check "$patch"
fi
