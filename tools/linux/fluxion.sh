#!/bin/sh
# starts fluxion-desktop with the SDL3 that's in lib/ next to it
here=$(dirname "$(readlink -f "$0")")
LD_LIBRARY_PATH="$here/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" exec "$here/fluxion-desktop" "$@"
