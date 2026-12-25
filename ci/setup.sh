#!/usr/bin/env bash
set -euo pipefail

sudo apt-get update -qq
sudo apt-get install -y -qq \
  bc bison flex libssl-dev libelf-dev libdw-dev libdwarf-dev \
  dwarves cpio kmod lz4 zstd device-tree-compiler python3 \
  clang lld llvm libclang-dev bindgen

if command -v rustup >/dev/null 2>&1; then
  rustup toolchain install 1.98.0 --profile minimal
  rustup default 1.98.0
else
  curl -sSf https://sh.rustup.rs | sh -s -- -y --profile minimal --default-toolchain 1.98.0
fi

export PATH="$HOME/.cargo/bin:$PATH"
rustup component add rust-src rustfmt --toolchain 1.98.0
cargo install --locked --force bindgen-cli --version 0.73.2
export LIBCLANG_PATH="$(llvm-config --libdir)"
clang --version | head -n1
ld.lld --version | head -n1
rustc --version
bindgen --version
pahole --version
