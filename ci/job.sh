#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
CI_DIR="${CI_DIR:-$ROOT}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
EXPECTED_BASE="30f711bf2e86daf05e50e320990dbcbe4b144edd"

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

# Restore the two upstream fixes that the fastrpc rebase conflict resolution lost.
gzip -dc "$CI_DIR/ci/patches/01-fastrpc-6.18.70-fixes.patch.gz" > /tmp/01.patch
git am --3way /tmp/01.patch

# Bring in the J716F hardware description from its independent pinned 7.4 source.
curl --fail --location --silent --show-error --retry 5 --retry-all-errors \
  'https://raw.githubusercontent.com/windows0041/J716F-ubuntu/59a38b00bbcad352ae6ea0db3163268551f17a5f/kernel/linux-7.4-rc2/arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts' \
  -o /tmp/j716f-7.4.dts
printf '%s  %s\n' 'df6f60dd53212cee3374c285148a0259b35ec0a1d08a5133185dea06f189cca6' /tmp/j716f-7.4.dts | sha256sum -c -
cp /tmp/j716f-7.4.dts arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts
gzip -dc "$CI_DIR/ci/patches/02-j716f-dts-6.18-adjustment.patch.gz" > /tmp/02.patch
git apply --check /tmp/02.patch
git apply /tmp/02.patch
git add arch/arm64/boot/dts/qcom/sm8250-lenovo-j716f.dts
git commit --quiet -F "$CI_DIR/ci/messages/02-dts.txt"

# Register the J716F target and teach the stock-FDT handoff its Lenovo marker.
gzip -dc "$CI_DIR/ci/patches/03-j716f-target-registration.patch.gz" > /tmp/03.patch
git am --3way /tmp/03.patch

git push origin HEAD:refs/heads/j716f-6.18.70
echo "pushed j716f-6.18.70 at $(git rev-parse HEAD)"

source "$CI_DIR/ci/setup.sh"
OPLUS_TARGET=j716f BUILD_MODE=fast ./build.sh dtb --single
