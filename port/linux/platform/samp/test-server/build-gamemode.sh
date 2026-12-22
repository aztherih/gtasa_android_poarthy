#!/bin/sh
# Compile the SA-MP test gamemode with the Pawn compiler bundled in the open.mp server package.
# Usage: sh port/linux/platform/samp/test-server/build-gamemode.sh <open.mp Server dir>
set -eu

server="$1"
here="$(cd "$(dirname "$0")" && pwd)"

if [ ! -x "$server/qawno/pawncc" ]; then
  echo "pawncc not found in $server/qawno" >&2
  exit 1
fi

cp "$here/gamemode/samp_test.pwn" "$server/gamemodes/samp_test.pwn"
rm -f "$server/gamemodes/samp_test.amx"

(
  cd "$server/qawno"
  LD_LIBRARY_PATH="$PWD${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    ./pawncc -i include -o ../gamemodes/samp_test.amx ../gamemodes/samp_test.pwn
)

test -f "$server/gamemodes/samp_test.amx"
echo "compiled $server/gamemodes/samp_test.amx"
