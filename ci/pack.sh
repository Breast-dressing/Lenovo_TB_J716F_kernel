#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="${GITHUB_WORKSPACE:-$(pwd)}"
REPO_DIR="${REPO_DIR:-$ROOT/target}"
CI_DIR="${CI_DIR:-$ROOT}"
CORE_RUN_ID="${CORE_RUN_ID:-}"
SHELL_RELEASE_ID="${SHELL_RELEASE_ID:-}"
CMDLINE_PREFIX="${CMDLINE_PREFIX:-}"
CMDLINE_DROP="${CMDLINE_DROP:-}"
if [ -z "$CORE_RUN_ID" ] && [ -f "$CI_DIR/ci/pack-args" ]; then
  # shellcheck disable=SC1091
  . "$CI_DIR/ci/pack-args"
fi
CORE_RUN_ID="${CORE_RUN_ID:-51558785625}"
SHELL_RELEASE_ID="${SHELL_RELEASE_ID:-495947870}"
SHELL_ASSET_NAME="j716f-stock-boot-shell.tar.gz"
SHELL_SHA256="b93baa5df329477aee3849fd82008ee210b472885dbad3a2b0fb0fb880bb0ea0"
TARGET_BRANCH="j716f-6.18.70-isning"

cd "$REPO_DIR"
git config user.name 'j716f-ci'
git config user.email 'ci@j716f.local'
git fetch origin "$TARGET_BRANCH"
git checkout -B "$TARGET_BRANCH" "origin/$TARGET_BRANCH"

test -f tools/sm8250/pack_j716f_boot.py
target_head="$(git rev-parse HEAD)"
packer_commit="$(git log -1 --format=%H -- tools/sm8250/pack_j716f_boot.py)"
echo "target head: $target_head"
echo "packer commit: $packer_commit"

release_json="$(curl -fsSL \
  -H "Authorization: Bearer ${GH_TOKEN}" \
  -H "Accept: application/vnd.github+json" \
  "https://api.github.com/repos/${GITHUB_REPOSITORY}/releases/${SHELL_RELEASE_ID}")"
asset_id="$(printf '%s' "$release_json" | jq -r --arg name "$SHELL_ASSET_NAME" \
  '.assets[] | select(.name == $name) | .id' | head -n 1)"
if [ -z "$asset_id" ] || [ "$asset_id" = "null" ]; then
  echo "error: $SHELL_ASSET_NAME is not attached to draft release $SHELL_RELEASE_ID" >&2
  exit 1
fi
curl -fsSL \
  -H "Authorization: Bearer ${GH_TOKEN}" \
  -H "Accept: application/octet-stream" \
  -o /tmp/j716f-shell.tar.gz \
  "https://api.github.com/repos/${GITHUB_REPOSITORY}/releases/assets/${asset_id}"
printf '%s  %s\n' "$SHELL_SHA256" /tmp/j716f-shell.tar.gz | sha256sum -c -

rm -rf /tmp/j716f-shell
mkdir -p /tmp/j716f-shell
tar -xzf /tmp/j716f-shell.tar.gz -C /tmp/j716f-shell
test -f /tmp/j716f-shell/j716f-stock-boot-shell/header.bin
test -f /tmp/j716f-shell/j716f-stock-boot-shell/ramdisk.bin
test -f /tmp/j716f-shell/j716f-stock-boot-shell/dtb.bin

rm -rf /tmp/j716f-core
mkdir -p /tmp/j716f-core
gh run download "$CORE_RUN_ID" \
  --repo "$GITHUB_REPOSITORY" \
  --name j716f-61870-core \
  --dir /tmp/j716f-core
image="$(find /tmp/j716f-core -type f -name Image -print -quit)"
if [ -z "$image" ]; then
  echo "error: Image not found in j716f-61870-core artifact" >&2
  exit 1
fi
dtb="$(find /tmp/j716f-core -type f -name 'sm8250-lenovo-j716f.dtb' -print -quit)"
if [ -z "$dtb" ]; then
  echo "error: sm8250-lenovo-j716f.dtb not found in j716f-61870-core artifact" >&2
  exit 1
fi

mkdir -p out/boot
pack_args=()
if [ -n "$CMDLINE_DROP" ]; then
  read -r -a drop_prefixes <<< "$CMDLINE_DROP"
  for prefix in "${drop_prefixes[@]}"; do
    pack_args+=(--drop-cmdline-prefix "$prefix")
  done
fi
if [ -n "$CMDLINE_PREFIX" ]; then
  pack_args+=(--prepend-cmdline "$CMDLINE_PREFIX")
fi
python3 tools/sm8250/pack_j716f_boot.py \
  --shell-dir /tmp/j716f-shell/j716f-stock-boot-shell \
  --kernel-image "$image" \
  --dtb-file "$dtb" \
  "${pack_args[@]}" \
  --out out/boot/j716f-61870-boot.img
test "$(stat -c%s out/boot/j716f-61870-boot.img)" = 100663296

sha256sum out/boot/j716f-61870-boot.img > out/boot/SHA256SUMS
kernel_sha256="$(sha256sum "$image" | cut -d' ' -f1)"
dtbsha256="$(sha256sum "$dtb" | cut -d' ' -f1)"
boot_sha256="$(cut -d' ' -f1 out/boot/SHA256SUMS)"
{
  echo "J716F 6.18.70 boot image"
  echo "date_utc=$(date -u +%FT%TZ)"
  echo "target_head=$target_head"
  echo "packer_commit=$packer_commit"
  echo "core_run_id=$CORE_RUN_ID"
  echo "shell_release_id=$SHELL_RELEASE_ID"
  echo "shell_sha256=$SHELL_SHA256"
  echo "cmdline_prefix=$CMDLINE_PREFIX"
  echo "cmdline_drop=$CMDLINE_DROP"
  echo "kernel_image_sha256=$kernel_sha256"
  echo "dtb_sha256=$dtbsha256"
  echo "boot_sha256=$boot_sha256"
} > out/boot/BUILD-INFO.txt

echo "boot artifact ready: out/boot/j716f-61870-boot.img sha256=$boot_sha256"
