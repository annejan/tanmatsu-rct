#!/bin/bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-only
# PC build of the patched engine, headless (openrct2-cli), with upstream's own
# CMake: host/eng is the patched tree, host/pceng the build. One core.
#   tools/host/build.sh            build
# Needs libzip (host/deps has one), libpng, zlib, ICU, nlohmann-json, openssl.
set -eu
R=$(cd "$(dirname "$0")/../.." && pwd)
python3 "$R/components/openrct2/patch_engine.py" "$R/host/eng" --all
sed -i 's/-Werror//' "$R/host/eng/CMakeLists.txt"
if [ ! -f "$R/host/pceng/build.ninja" ]; then
  PKG_CONFIG_PATH=$R/host/deps/lib64/pkgconfig cmake -S "$R/host/eng" -B "$R/host/pceng" -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS_RELWITHDEBINFO="-O2 -g1 -DNDEBUG" \
    -DCMAKE_CXX_FLAGS="-w -include cstdint -include cstring -include limits -include stdexcept -include optional -include string -include algorithm -include cstdio" \
    -DDISABLE_GUI=ON -DDISABLE_NETWORK=ON -DDISABLE_HTTP=ON -DDISABLE_DISCORD_RPC=ON -DENABLE_SCRIPTING=OFF \
    -DDISABLE_TTF=ON -DENABLE_LIGHTFX=OFF -DDISABLE_GOOGLE_BENCHMARK=ON -DDOWNLOAD_TITLE_SEQUENCES=OFF \
    -DDOWNLOAD_OBJECTS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5 >/dev/null
fi
taskset -c 3 ninja -C "$R/host/pceng" -j1 "$@"
