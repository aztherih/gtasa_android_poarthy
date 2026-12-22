#!/bin/sh
# Fetch the open.mp RakNet fork (the client build) at the commit the SA-MP client was tested with.
# Usage: sh port/linux/platform/samp/fetch-raknet.sh [destination]
set -eu

dest="${1:-deps/raknet}"
rev="${RAKNET_REV:-b4d5d68169f235ea9ac69181ad5b57f7140dcfbb}"

if [ -f "$dest/CMakeLists.txt" ]; then
  echo "RakNet already present at $dest"
  exit 0
fi

rm -rf "$dest"
git clone --filter=blob:none --no-checkout https://github.com/openmultiplayer/RakNet.git "$dest"
git -C "$dest" fetch --depth 1 origin "$rev"
git -C "$dest" checkout --detach FETCH_HEAD
echo "RakNet $rev at $dest"
