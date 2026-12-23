#!/bin/sh
# Compile every SA-MP test gamemode with the Pawn compiler bundled in open.mp.
# Usage: sh port/linux/platform/samp/test-server/build-gamemode.sh <open.mp Server dir>
set -eu

server="$1"
here="$(cd "$(dirname "$0")" && pwd)"

if [ ! -x "$server/qawno/pawncc" ]; then
  echo "pawncc not found in $server/qawno" >&2
  exit 1
fi

if [ ! -d "$server/gamemodes" ]; then
  mkdir -p "$server/gamemodes"
fi

for src in "$here"/gamemode/*.pwn; do
  name="$(basename "$src" .pwn)"
  cp "$src" "$server/gamemodes/$name.pwn"
  rm -f "$server/gamemodes/$name.amx"
  echo "compiling $name"
  (
    cd "$server/qawno"
    LD_LIBRARY_PATH="$PWD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
      ./pawncc -i=include -o="../gamemodes/$name" "../gamemodes/$name.pwn"
  )
  test -f "$server/gamemodes/$name.amx"
  echo "compiled $server/gamemodes/$name.amx"
done
