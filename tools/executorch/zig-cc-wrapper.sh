#!/bin/sh
# translate -march values XNNPACK uses into zig -mcpu names
args=""
cpu="-mcpu=cortex_a7"
for a in "$@"; do
  case "$a" in
    -march=armv8.2-a*) cpu="-mcpu=cortex_a55+fullfp16+dotprod" ;;
    -march=armv8-a*|-march=armv8*) cpu="-mcpu=cortex_a53" ;;
    -march=armv7*) cpu="-mcpu=cortex_a7" ;;
    -march=armv6*) cpu="-mcpu=cortex_a7" ;;
    -mfpu=*) ;;
    *) set -- "$@" "$a" ;;
  esac
  shift
done
exec python3 -m ziglang cc -target arm-linux-musleabihf -D_GNU_SOURCE $cpu "$@"
