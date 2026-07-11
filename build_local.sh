#!/usr/bin/env bash
# Local verification build using the NDK present on this machine (r27c).
# Produces the same arm64 .so that GitHub Actions builds with r29.
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"
EXT="$ROOT"
NDK="/opt/android-ndk/android-ndk-r27c"
API=24
ABI=arm64-v8a
TOOLCHAIN="$NDK/toolchains/llvm/prebuilt/linux-x86_64"
export PATH="$TOOLCHAIN/bin:$PATH"

echo "[*] Configuring lethal (no Dobby, KittyMemoryEx + inline hook)..."
rm -rf "$ROOT/build"
cmake -S "$ROOT" -B "$ROOT/build" \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-$API \
  -DCMAKE_BUILD_TYPE=Release
echo "[*] Building lethal .so..."
cmake --build "$ROOT/build" -j"$(nproc)"
echo "[+] Done: $(find "$ROOT/build" -name 'liblethal.so')"
