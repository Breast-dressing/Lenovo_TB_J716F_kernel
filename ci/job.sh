#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
CI_DIR="${CI_DIR:-$ROOT}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
EXPECTED_BASE="675001f98f65ee19cdd35f6ced98039c66d0f1c1"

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

gzip -dc "$CI_DIR/ci/patches/04-j716f-adsp-heap.patch.gz" > /tmp/04.patch
git am --3way /tmp/04.patch
git push origin HEAD:refs/heads/j716f-6.18.70

source "$CI_DIR/ci/setup.sh"
OPLUS_TARGET=j716f BUILD_MODE=fast ./build.sh dtb --single
ls -lh out/core/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dtb
