#!/usr/bin/env bash
# Builds the .deb package on Ubuntu / Linux Mint / Debian.
#   ./build-deb.sh            build only          -> build/file-server_<version>_<arch>.deb
#   ./build-deb.sh --install  build, then install it (asks for your password)
set -euo pipefail
cd "$(dirname "$0")"

VERSION="$(tr -d '\r\n ' < VERSION).0"
[ -n "${APP_VERSION:-}" ] && VERSION="$APP_VERSION"

if ! command -v cmake >/dev/null || ! command -v g++ >/dev/null || ! command -v git >/dev/null || ! dpkg -s qt6-base-dev >/dev/null 2>&1; then
  echo ">> Installing build tools (asks for your password)..."
  sudo apt-get update
  sudo apt-get install -y build-essential cmake git qt6-base-dev libgl1-mesa-dev libxkbcommon-dev
fi

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DAPP_VERSION="$VERSION"
cmake --build build --parallel "$(nproc)"
(cd build && cpack -G DEB)

DEB="$(ls -1 build/file-server_*.deb | head -n1)"
echo
echo "Package ready: $DEB"
if [ "${1:-}" = "--install" ]; then
  sudo apt-get install -y "./$DEB"
  echo "Installed. Open 'File Server' from the applications menu."
else
  echo "Install it with:  sudo apt install ./$DEB"
fi
