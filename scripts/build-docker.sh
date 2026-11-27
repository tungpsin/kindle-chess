#!/bin/bash
# Reproducible build environment for KindleChess.
#
#   docker run --rm --privileged -v "$PWD:/work" -v kindlechess-cache:/cache \
#     ubuntu:24.04 bash /work/scripts/build-docker.sh
#
# It installs the KindleModding toolchain and SDK, cross-compiles Stockfish
# and the app for armv7 and leaves the result in builddir_kindlehf/.
set -euxo pipefail

REPO=/work
CACHE="${CACHE_DIR:-/cache}"
TARGET=arm-kindlehf-linux-gnueabihf
KOX_RELEASE="${KOX_RELEASE:-2026.08}"
STOCKFISH_TAG="${STOCKFISH_TAG:-sf_15}"

export DEBIAN_FRONTEND=noninteractive

apt-get update -qq
apt-get install -y -qq --no-install-recommends \
  autoconf automake bison flex gawk libtool libtool-bin libncurses-dev \
  curl file git gperf help2man texinfo unzip wget sed libarchive-dev nettle-dev \
  meson ninja-build pkg-config zip python3 make binutils sudo aria2 \
  e2fsprogs zstd xz-utils ca-certificates build-essential

mkdir -p /root/x-tools "$CACHE"

# ---------------------------------------------------------------- toolchain
if [ ! -d "/root/x-tools/$TARGET" ]; then
  cd /root
  if [ ! -f "$CACHE/kindlehf.tar.zst" ]; then
    curl -fL --retry 3 -o "$CACHE/kindlehf.tar.zst" \
      "https://github.com/koreader/koxtoolchain/releases/download/${KOX_RELEASE}/kindlehf.tar.zst"
  fi
  tar --zstd -xf "$CACHE/kindlehf.tar.zst" -C /root
fi

# ---------------------------------------------------------------------- SDK
# The SDK extracts the Kindle's own libraries from the firmware, so the
# sysroot matches the device exactly.
if [ ! -f "/root/x-tools/$TARGET/meson-crosscompile.txt" ]; then
  if [ ! -d /root/kindle-sdk ]; then
    git clone --recursive --depth=1 https://github.com/KindleModding/kindle-sdk.git /root/kindle-sdk
  fi
  cd /root/kindle-sdk
  chmod +x ./gen-sdk.sh
  mkdir -p "./cache/$TARGET"
  cp -n "$CACHE"/firmware_*.bin "./cache/$TARGET/" 2>/dev/null || true
  ./gen-sdk.sh kindlehf
fi

# --------------------------------------------------------------- stockfish
# Stockfish with classical evaluation and without an embedded NNUE net: the
# default net alone is 108 MB, which is a lot to ship to a Kindle.
if [ ! -f /root/stockfish-kindle ]; then
  if [ ! -d /root/Stockfish ]; then
    git clone --depth=1 --branch "$STOCKFISH_TAG" https://github.com/official-stockfish/Stockfish.git /root/Stockfish
  fi
  cd /root/Stockfish/src
  make clean >/dev/null 2>&1
  sed -i 's|o\["Use NNUE"\]              << Option(true, on_use_NNUE);|o["Use NNUE"]              << Option(false, on_use_NNUE);|' ucioption.cpp
  python3 - <<'PY'
lines = open("Makefile").read().split("\n")
start = next(i for i, l in enumerate(lines) if l.startswith("net:"))
end = next(i for i, l in enumerate(lines) if l.startswith("# clean binaries and objects"))
lines[start:end] = ["net:", '\t@echo "Skipping NNUE net download (classical evaluation build)"', ""]
open("Makefile", "w").write("\n".join(lines))
PY
  export LDFLAGS="-static-libstdc++ -static-libgcc"
  make -j"$(nproc)" build \
    ARCH=armv7 \
    COMP=gcc \
    EXTRACXXFLAGS="-DNNUE_EMBEDDING_OFF" \
    COMPCXX="/root/x-tools/$TARGET/bin/$TARGET-g++"
  "/root/x-tools/$TARGET/bin/$TARGET-strip" stockfish || true
  install -m 0755 stockfish /root/stockfish-kindle
fi
file /root/stockfish-kindle

# ------------------------------------------------------------------- build
cd "$REPO"
rm -rf builddir_kindlehf
meson setup --cross-file "/root/x-tools/$TARGET/meson-crosscompile.txt" \
  -Dengine=/root/stockfish-kindle builddir_kindlehf
meson compile -C builddir_kindlehf
"/root/x-tools/$TARGET/bin/$TARGET-strip" builddir_kindlehf/kindlechess
file builddir_kindlehf/kindlechess
ls -la builddir_kindlehf/kindlechess

echo "=== BUILD OK ==="
