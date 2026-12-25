#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
CI_DIR="${CI_DIR:-$ROOT}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
EXPECTED_BASE="9911df3764667d0c2796ad456813faea551a6eab"

cd "$REPO_DIR"
git config user.name 'j716f-ci'
git config user.email 'ci@j716f.local'

git fetch origin j716f-6.18.70-isning
git checkout -B j716f-6.18.70-isning origin/j716f-6.18.70-isning

head_sha="$(git rev-parse HEAD)"
if [ "$head_sha" != "$EXPECTED_BASE" ]; then
  echo "error: unexpected j716f-6.18.70-isning base $head_sha (expected $EXPECTED_BASE)" >&2
  exit 1
fi

echo "building J716F clean android17-6.18.70 + isning 6.18 port at $head_sha"

source "$CI_DIR/ci/setup.sh"
BUILD_MODE=fast ./build-isning.sh
