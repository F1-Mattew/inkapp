#!/bin/sh
# kobo-probe3.sh - READ-ONLY. Pen capture, firmware-update baseline, and what probes 1-2 left open.
# Writes only into its own folder: probe3-<time>.txt and pen-<time>.bin (raw pen events).
# Launch from NickelMenu:
#   menu_item:main:Probe device 3:cmd_spawn:quiet:exec /mnt/onboard/.adds/probe/kobo-probe3.sh
# HOW TO USE: tap the entry, open a notebook within 3 s, then for 20 s:
#   hover the pen without touching, draw slowly, draw fast, tilt the pen, press its button,
#   use the eraser/highlighter if it has one, and touch the screen with a finger once.
# Run it again after a firmware update: diff the two reports.

DIR="$(cd "$(dirname "$0")" && pwd)"
TS="$(date +%Y%m%d-%H%M%S)"
OUT="$DIR/probe3-$TS.txt"
exec > "$OUT" 2>&1

sec() { echo; echo "=================== $1 ==================="; }
run() { echo "--- \$ $*"; "$@" 2>&1 | head -n 300; }
show() { for f in "$@"; do [ -e "$f" ] && { echo "--- $f"; head -c 8000 "$f" 2>&1; echo; }; done; }

sec "1. Pen and touch capture (20 s, Nickel keeps its own copy of every event)"
sleep 3
PEN="$DIR/pen-$TS.bin"; ACC="/tmp/acc-$TS.bin"
cat /dev/input/event1 > "$PEN" & P1=$!
cat /dev/input/event2 > "$ACC" & P2=$!
O0=""; for i in 1 2 3 4 5 6 7 8 9 10; do O0="$O0 $(cat /sys/devices/system/cpu/online)"; sleep 2; done
kill $P1 $P2 2>/dev/null; wait 2>/dev/null
echo "pen raw: $(wc -c < "$PEN") bytes in $PEN (16-byte input_event records)"
echo "accelerometer: $(wc -c < "$ACC") bytes"; rm -f "$ACC"
echo "cpu online during capture (every 2 s):$O0"

sec "2. CPU: why cpu1 stays offline (MediaTek hot-plug)"
run sh -c 'ls /proc/hps /proc/ppm /sys/power/cpuhotplug 2>/dev/null'
run sh -c 'for f in /proc/hps/* /proc/ppm/*; do [ -f "$f" ] && echo "$f: $(head -c 300 $f 2>/dev/null | tr "\n" " ")"; done 2>/dev/null | head -60'
echo "--- 4 s of busy work on two threads: does cpu1 come online?"
( i=0; while [ $i -lt 200000 ]; do i=$((i+1)); done ) & B1=$!
( i=0; while [ $i -lt 200000 ]; do i=$((i+1)); done ) & B2=$!
for i in 1 2 3 4; do echo "t=$i online=$(cat /sys/devices/system/cpu/online) freq=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq)"; sleep 1; done
kill $B1 $B2 2>/dev/null; wait 2>/dev/null

sec "3. Firmware-update baseline (compare after updating)"
show /mnt/onboard/.kobo/version /usr/local/Kobo/revinfo /usr/local/Kobo/install.log
run sh -c 'ls -la --full-time /mnt/onboard/.kobo/version /usr/local/Kobo/nickel /usr/local/Kobo/libnickel.so.1.0.0 2>/dev/null || ls -la /mnt/onboard/.kobo/version /usr/local/Kobo/nickel'
run sh -c 'md5sum /usr/local/Kobo/nickel /usr/local/Kobo/libnickel.so.1.0.0 /usr/local/Kobo/sickel /lib/libc-2.11.1.so /etc/init.d/rcS 2>/dev/null'
run sh -c 'ls /usr/local/Kobo/platforms /usr/local/Kobo/plugins /usr/local/Kobo/imageformats /usr/local/Kobo/udev 2>/dev/null'
run sh -c 'ls -la /usr/local/Kobo/udev /lib/udev/rules.d /etc/udev 2>/dev/null'
run sh -c 'cat /lib/udev/rules.d/*kobo* /usr/local/Kobo/udev/*.rules 2>/dev/null | head -60'
echo "--- what launches SSH (and which marker file it reads)"
show /etc/init.d/ssh
run sh -c 'ls -la /data/init_bin 2>/dev/null'
run sh -c 'ls /usr/local/Kobo/*.sh; cat /usr/local/Kobo/sickel-launcher.sh /usr/local/Kobo/iink-launcher.sh 2>/dev/null'
echo "--- the contract our apps depend on"
for p in /tmp/nickel-hardware-status /dev/fb0 /dev/input/event1 /dev/uinput /sys/class/backlight/lm3630a_led/brightness /sys/class/backlight/lm3630a_led/color /sys/class/graphics/fb0/device/waveform_modes /sys/class/graphics/fb0/device/force_update_mode /sys/power/state /proc/hwtcon/cmd; do
  [ -e "$p" ] && echo "present: $p $(ls -la "$p" | cut -c1-10)" || echo "MISSING: $p"
done
show /sys/class/graphics/fb0/device/waveform_modes

sec "4. Suspend failures (hwtcon busy, errno -16)"
show /sys/kernel/debug/suspend_stats
run sh -c 'dmesg | grep -i -E "PM: |suspend|resume|hwtcon.*(busy|-16|fail)|Freezing" | tail -n 60'

sec "5. Fonts known to Nickel (Fontickel D-Bus, read-only)"
NPID="$(pidof nickel | cut -d' ' -f1)"
[ -n "$NPID" ] && export $(tr '\0' '\n' < /proc/$NPID/environ | grep -E '^DBUS_SESSION_BUS_ADDRESS=')
run dbus-send --session --print-reply --dest=com.kobo.nickel.Fontickel / com.kobo.nickel.Fontickel.fonts
run sh -c 'ls -la /usr/local/Kobo/fonts /mnt/onboard/fonts /mnt/onboard/fonts/kobo 2>/dev/null | head -40'

sec "6. Nickel D-Bus object paths"
for path in /nickel /Nickel /com/kobo/nickel /mndbus /org/kobo; do
  echo "--- $path"; dbus-send --session --print-reply --dest=:1.10 $path org.freedesktop.DBus.Introspectable.Introspect 2>&1 | head -30
done
U="$(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames | grep -o '":1\.[0-9]*"' | tr -d '"')"
for u in $U; do p=$(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID string:$u 2>/dev/null | awk '/uint32/{print $2}'); [ "$p" = "$NPID" ] && echo "nickel is $u"; done

sec "7. ExecuTorch bench (only if bench/ is present)"
B="$DIR/bench"
if [ -f "$B/et-bench-armhf-static" ]; then
  mkdir -p /tmp/probe3 && cp -f "$B"/* /tmp/probe3/ && chmod 755 /tmp/probe3/*-static && cd /tmp/probe3
  for T in 50 100 200; do echo "--- ExecuTorch T=$T"; ./et-bench-armhf-static seq_static.pte $T 4 5 2>&1 | tail -n 8; echo "online=$(cat /sys/devices/system/cpu/online)"; done
  M=/mnt/onboard/.adds/mathbook/models/math.seq
  [ -f "$M" ] && for T in 50 100 200; do echo "--- seq.c T=$T"; ./seq-bench-armhf-static "$M" $T 2>&1; done
  ( ./et-bench-armhf-static seq_static.pte 200 4 20 >/dev/null 2>&1 & P=$!; sleep 1; grep -E 'VmHWM|VmRSS' /proc/$P/status; wait $P )
  cd / && rm -rf /tmp/probe3
else echo "bench/ not installed: skipped"; fi

sec "done"
date
sync
