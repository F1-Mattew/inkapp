#!/bin/sh
# kobo-probe.sh - READ-ONLY inventory of a Kobo's firmware and hardware.
# Runs on the device (busybox sh). Writes nothing outside its own output file.
# Launch from NickelMenu:
#   menu_item :main :Probe device :cmd_spawn :quiet :exec /mnt/onboard/.adds/probe/kobo-probe.sh
# Output: /mnt/onboard/.adds/probe/probe-<time>.txt (visible over USB)

DIR="$(cd "$(dirname "$0")" && pwd)"
OUT="$DIR/probe-$(date +%Y%m%d-%H%M%S).txt"
exec > "$OUT" 2>&1

sec() { echo; echo "=================== $1 ==================="; }
run() { echo "--- \$ $*"; "$@" 2>&1 | head -n 400; }
show() { for f in "$@"; do [ -e "$f" ] && { echo "--- $f"; head -c 20000 "$f" 2>&1; echo; }; done; }

sec "firmware"
show /mnt/onboard/.kobo/version /etc/version /usr/local/Kobo/revinfo
run ls -la /usr/local/Kobo/
run /bin/kobo_config.sh
for a in "" device-name branding screen-variant; do [ -x /usr/bin/hwdetect ] && run /usr/bin/hwdetect $a; done
[ -x /usr/bin/hwdetect.sh ] && run /usr/bin/hwdetect.sh
show /proc/version /proc/cmdline
run uname -a

sec "userland: libc, Qt, busybox, toolchain hints"
run ls -la /lib/ld-linux* /lib/libc.so* /lib/libc-* /usr/lib/libstdc++*
run sh -c '/lib/libc.so.6 2>&1 | head -2'
run sh -c 'ls /usr/lib /usr/local/Kobo 2>/dev/null | grep -i -E "qt|nickel|iink|myscript" | head -60'
run busybox
run file /usr/local/Kobo/nickel
show /etc/os-release /etc/issue

sec "cpu, memory, storage"
show /proc/cpuinfo /proc/meminfo
show /sys/devices/system/cpu/possible /sys/devices/system/cpu/online
run sh -c 'for f in /sys/devices/system/cpu/cpu0/cpufreq/*; do echo "$f: $(cat $f 2>/dev/null)"; done'
run df -h
run cat /proc/mounts
run cat /proc/partitions

sec "display: framebuffer and hwtcon"
run sh -c 'for f in /sys/class/graphics/fb0/*; do [ -f "$f" ] && echo "$f: $(head -c 300 $f 2>/dev/null)"; done'
run ls -la /proc/hwtcon /sys/class/misc 2>&1
run sh -c 'for f in /proc/hwtcon/*; do [ "$(basename $f)" = cmd ] && continue; echo "--- $f"; head -c 4000 $f 2>/dev/null; done'
[ -x /mnt/onboard/.adds/koreader/fbink ] && run /mnt/onboard/.adds/koreader/fbink -e
command -v fbink >/dev/null && run fbink -e

sec "input devices (touch, stylus, keys)"
show /proc/bus/input/devices
run sh -c 'for e in /sys/class/input/event*; do echo "$e: $(cat $e/device/name 2>/dev/null)"; done'
run ls -la /dev/input /dev/input/by-path /dev/uinput
run sh -c 'grep -l . /sys/bus/i2c/devices/*/name 2>/dev/null | while read f; do echo "$f: $(cat $f)"; done'

sec "power, battery, front light"
show /sys/power/state /sys/power/state-extended /sys/power/mem_sleep /sys/power/wakeup_count
run sh -c 'for d in /sys/class/power_supply/*; do echo "== $d"; for f in $d/*; do [ -f "$f" ] && echo "$(basename $f): $(head -c 200 $f 2>/dev/null)"; done; done'
run sh -c 'for d in /sys/class/backlight/* /sys/class/leds/*; do echo "== $d"; for f in brightness max_brightness actual_brightness color; do [ -f $d/$f ] && echo "$f: $(cat $d/$f)"; done; done'

sec "Nickel and its helpers"
run ps
run ls -la /tmp/nickel-hardware-status /run/kobo /run/kobo/udev /run/kobo/udev/fifo
echo "--- processes holding input devices and the framebuffer open"
for p in /proc/[0-9]*; do
  for fd in "$p"/fd/*; do
    t="$(readlink "$fd" 2>/dev/null)"
    case "$t" in /dev/input/*|/dev/fb*|/dev/hwtcon*) echo "pid ${p#/proc/} ($(cat $p/comm 2>/dev/null)): $t";; esac
  done
done | sort -u
run cat /proc/bus/input/handlers
run ls -la /etc/init.d /etc/udev/rules.d
show /etc/init.d/rcS /etc/rc.local /etc/init.d/z-nickel-hardware-status /etc/init.d/display-init.sh
NPID="$(pidof nickel | cut -d' ' -f1)"
if [ -n "$NPID" ]; then
  echo "--- nickel environ (names only)"; tr '\0' '\n' < /proc/$NPID/environ | cut -d= -f1
  export $(tr '\0' '\n' < /proc/$NPID/environ | grep -E '^DBUS_SESSION_BUS_ADDRESS=')
  echo "--- nickel memory"; grep -E 'VmRSS|VmSize|Threads' /proc/$NPID/status
fi

sec "D-Bus services (read-only introspection)"
if command -v dbus-send >/dev/null; then
  run dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames
  run dbus-send --system --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames
  run dbus-send --session --print-reply --dest=com.kobo.watchdog.Sickel / org.freedesktop.DBus.Introspectable.Introspect
fi

sec "network (no secrets)"
run ip addr
run ls /sys/class/net
run sh -c 'cat /proc/net/wireless'

sec "homebrew already installed"
run ls -la /mnt/onboard/.adds /mnt/onboard/.adds/nm /mnt/onboard/.adds/kfmon /usr/local/Kobo/imageformats
run sh -c 'ls /usr/local/Kobo/imageformats | grep -i -E "nm|nickel|hook"'

sec "kernel log (last 300 lines)"
run sh -c 'dmesg | tail -n 300'

sec "done"
date
sync
