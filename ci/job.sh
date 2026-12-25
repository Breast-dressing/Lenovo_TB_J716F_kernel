#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
CI_DIR="${CI_DIR:-$ROOT}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
EXPECTED_BASE="86b887f127b69765e12abfec14979bb275d12580"

cd "$REPO_DIR"
git config user.name 'j716f-ci'
git config user.email 'ci@j716f.local'

git fetch origin j716f-6.18.70
git checkout -B j716f-6.18.70 origin/j716f-6.18.70

head_sha="$(git rev-parse HEAD)"
if [ "$head_sha" != "$EXPECTED_BASE" ]; then
  echo "error: unexpected j716f-6.18.70 base $head_sha (expected $EXPECTED_BASE)" >&2
  exit 1
fi

echo "building J716F 6.18.70 boot21 command-mode DSI recovery kernel at $head_sha"

source "$CI_DIR/ci/setup.sh"
OPLUS_TARGET=j716f BUILD_MODE=fast ./build.sh core --single-dtb
