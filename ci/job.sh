#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
CI_DIR="${CI_DIR:-$ROOT}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
EXPECTED_BASE="fdf08164f5894f0eb513e2832a71cc6531a5bef2"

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

cat "$CI_DIR"/ci/chunks/batch1-?? > /tmp/j716f-batch1.tar.gz
printf '%s  %s\n' 'effdbf67885833ea52e8c733f8641256673255adf4d5331c3d34359912c4f132' /tmp/j716f-batch1.tar.gz | sha256sum -c -
rm -rf /tmp/j716f-batch1
tar -xzf /tmp/j716f-batch1.tar.gz -C /tmp
for p in /tmp/j716f-batch1/*.patch; do
  git am --3way "$p"
done

git push origin HEAD:refs/heads/j716f-6.18.70
echo "pushed J716F display/touch batch at $(git rev-parse HEAD)"

source "$CI_DIR/ci/setup.sh"
OPLUS_TARGET=j716f BUILD_MODE=fast ./build.sh core --single-dtb
