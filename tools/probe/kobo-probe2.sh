#!/bin/sh
# kobo-probe2.sh - second, targeted READ-ONLY probe, built from what probe 1 found.
# Writes only its own report (next to this script) and scratch copies in /tmp/probe2.
# Launch from NickelMenu:
#   menu_item:main:Probe device 2:cmd_spawn:quiet:exec /mnt/onboard/.adds/probe/kobo-probe2.sh
# Optional: put et-bench-armhf-static, seq-bench-armhf-static and seq_static.pte in
# /mnt/onboard/.adds/probe/bench/ to measure ExecuTorch on the device.

DIR="$(cd "$(dirname "$0")" && pwd)"
OUT="$DIR/probe2-$(date +%Y%m%d-%H%M%S).txt"
exec > "$OUT" 2>&1

sec() { echo; echo "=================== $1 ==================="; }
run() { echo "--- \$ $*"; "$@" 2>&1 | head -n 300; }
show() { for f in "$@"; do [ -e "$f" ] && { echo "--- $f"; head -c 8000 "$f" 2>&1; echo; }; done; }
cpus() { echo "online=$(cat /sys/devices/system/cpu/online) freq=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq) temp=$(cat /sys/class/thermal/thermal_zone0/temp 2>/dev/null)"; }

sec "1. CPU hot-plug, frequency and thermal (why was only cpu0 online?)"
cpus
show /sys/devices/system/cpu/cpu1/online /sys/devices/system/cpu/kernel_max
show /sys/devices/system/cpu/cpu0/cpufreq/stats/time_in_state /sys/devices/system/cpu/cpu0/cpufreq/stats/total_trans
run sh -c 'ls /sys/devices/system/cpu/cpufreq/ 2>/dev/null; for f in /sys/devices/system/cpu/cpufreq/interactive/*; do echo "$f: $(cat $f 2>/dev/null)"; done'
run sh -c 'ls -d /sys/devices/system/cpu/cpuhotplug* /sys/module/*hotplug* /sys/power/*hotplug* 2>/dev/null; for f in /sys/module/mt_hotplug*/parameters/* /sys/devices/system/cpu/cpuhotplug/*; do [ -f "$f" ] && echo "$f: $(cat $f 2>/dev/null)"; done'
run sh -c 'for z in /sys/class/thermal/thermal_zone*; do echo "$z: type=$(cat $z/type) temp=$(cat $z/temp) policy=$(cat $z/policy 2>/dev/null)"; for t in $z/trip_point_*_temp; do [ -f "$t" ] && echo "  $(basename $t)=$(cat $t)"; done; done'
run sh -c 'for c in /sys/class/thermal/cooling_device*; do echo "$c: $(cat $c/type) cur=$(cat $c/cur_state) max=$(cat $c/max_state)"; done'

sec "2. Real ExecuTorch and seq.c speed on this CPU (if bench/ is present)"
B="$DIR/bench"
if [ -x "$B/et-bench-armhf-static" ] || [ -f "$B/et-bench-armhf-static" ]; then
  mkdir -p /tmp/probe2 && cp -f "$B"/* /tmp/probe2/ && chmod 755 /tmp/probe2/*-static
  cd /tmp/probe2 || exit 1
  echo "before:"; cpus
  for T in 50 100 200; do
    echo "--- ExecuTorch XNNPACK fp32, T=$T (input points=$T, model length fixed at 200)"
    ./et-bench-armhf-static seq_static.pte $T 4 5 2>&1 | tail -n 8
    cpus
  done
  M=/mnt/onboard/.adds/mathbook/models/math.seq
  if [ -f "$M" ]; then
    for T in 50 100 200; do echo "--- your seq.c (scalar), T=$T"; ./seq-bench-armhf-static "$M" $T 2>&1; cpus; done
  else echo "no $M"; fi
  echo "--- pinned to cpu0 only (taskset), ExecuTorch T=200"
  command -v taskset >/dev/null && taskset 1 ./et-bench-armhf-static seq_static.pte 200 4 3 2>&1 | tail -n 4 || echo "taskset not available"
  echo "--- peak memory of the ExecuTorch run"
  ( ./et-bench-armhf-static seq_static.pte 200 4 20 >/dev/null 2>&1 & P=$!; sleep 1; grep -E 'VmHWM|VmRSS' /proc/$P/status; wait $P )
  cd / && rm -rf /tmp/probe2
else
  echo "bench/ not installed: skipped"
fi

sec "3. Libraries we could link against (names and versions only)"
run sh -c 'ls -la /lib /usr/lib 2>/dev/null | grep -E "\.so" | awk "{print \$NF, \$(NF-2)}" | head -200'
run sh -c 'find / -xdev \( -name "libstdc++*" -o -name "libQt*Core*" -o -name "libfreetype*" -o -name "libharfbuzz*" -o -name "libsqlite*" -o -name "libz.so*" -o -name "libpng*" -o -name "libjpeg*" -o -name "libdbus*" -o -name "libssl*" -o -name "libcrypto*" \) 2>/dev/null | head -60'
run sh -c 'strings /usr/local/Kobo/libnickel.so.1.0.0 2>/dev/null | grep -m5 -E "^Qt ?[0-9]\.|QT_[0-9]\.[0-9]+"'
run sh -c 'ls -d /usr/local/Qt* /usr/local/Trolltech* /usr/lib/qt* 2>/dev/null'

sec "4. Kernel configuration (selected options)"
if [ -e /proc/config.gz ]; then
  zcat /proc/config.gz | grep -E "^CONFIG_(HZ|PREEMPT|NR_CPUS|HOTPLUG_CPU|CPU_FREQ_DEFAULT|KERNEL_MODE_NEON|NEON|VFP|ARM_LPAE|HIGHMEM|ZRAM|ZSMALLOC|SWAP|CGROUPS|MEMCG|CPUSETS|UINPUT|INPUT_EVDEV|FUSE_FS|SQUASHFS|OVERLAY_FS|PERF_EVENTS|HW_PERF_EVENTS|SECCOMP|NAMESPACES|USER_NS|FHANDLE|INOTIFY_USER|SIGNALFD|TIMERFD|EVENTFD|EPOLL|DEBUG_FS|MODULES|PM_AUTOSLEEP|PM_WAKELOCKS|ANDROID|ION|SYNC_FILE|DMA_SHARED_BUFFER)="
else echo "/proc/config.gz absent"; fi
show /proc/sys/kernel/perf_event_paranoid /proc/sys/vm/overcommit_memory /proc/sys/vm/min_free_kbytes
run sh -c 'lsmod 2>/dev/null; ls /drivers 2>/dev/null'

sec "5. Sleep, wake locks, wake sources"
show /sys/power/wake_lock /sys/power/wake_unlock /sys/power/autosleep /sys/power/pm_freeze_timeout
run sh -c 'head -n 40 /sys/kernel/debug/wakeup_sources 2>/dev/null'
run sh -c 'cat /sys/kernel/debug/suspend_stats 2>/dev/null'

sec "6. Display: waveform and panel"
run sh -c 'find / -xdev \( -iname "*.wbf" -o -iname "*waveform*" -o -iname "*.wrf" \) 2>/dev/null | while read f; do ls -la "$f"; done | head -20'
run sh -c 'ls /sys/class/graphics/fb0/device/ 2>/dev/null; for f in /sys/class/graphics/fb0/device/*; do [ -f "$f" ] && echo "$f: $(head -c 200 $f 2>/dev/null)"; done | head -40'
run sh -c 'ls /sys/module/ | grep -i -E "hwtcon|epd|tcon|fiti|jd99|sy76" ; for m in /sys/module/hwtcon*/parameters/*; do [ -f "$m" ] && echo "$m: $(cat $m)"; done'

sec "7. Input capabilities (bitmaps from sysfs)"
run sh -c 'for e in /sys/class/input/event*; do d=$e/device; echo "== $e $(cat $d/name)"; for c in ev key abs msc sw; do echo "  $c: $(cat $d/capabilities/$c 2>/dev/null)"; done; echo "  properties: $(cat $d/properties 2>/dev/null)"; done'
run sh -c 'ls /sys/bus/i2c/devices/2-0010/ 2>/dev/null; for f in /sys/bus/i2c/devices/2-0010/*; do [ -f "$f" ] && echo "$f: $(head -c 120 $f 2>/dev/null)"; done | head -30'

sec "8. D-Bus interfaces of Kobo services (introspection only)"
NPID="$(pidof nickel | cut -d' ' -f1)"
[ -n "$NPID" ] && export $(tr '\0' '\n' < /proc/$NPID/environ | grep -E '^DBUS_SESSION_BUS_ADDRESS=')
for n in com.kobo.myscript.Parser com.kobo.nickel.Strickel com.kobo.nickel.Fontickel; do
  run dbus-send --session --print-reply --dest=$n / org.freedesktop.DBus.Introspectable.Introspect
done
echo "--- which unique bus name is nickel?"
for u in $(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames | grep -o '":1\.[0-9]*"' | tr -d '"'); do
  p=$(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID string:$u 2>/dev/null | awk '/uint32/{print $2}')
  echo "$u pid=$p $(cat /proc/$p/comm 2>/dev/null)"
done
NU=""; for u in $(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.ListNames | grep -o '":1\.[0-9]*"' | tr -d '"'); do
  p=$(dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.GetConnectionUnixProcessID string:$u 2>/dev/null | awk '/uint32/{print $2}')
  [ "$p" = "$NPID" ] && NU=$u
done
[ -n "$NU" ] && run dbus-send --session --print-reply --dest=$NU / org.freedesktop.DBus.Introspectable.Introspect

sec "9. Nickel process: start, parent, open files (names only)"
if [ -n "$NPID" ]; then
  echo "nickel pid=$NPID ppid=$(awk '{print $4}' /proc/$NPID/stat) start_ticks=$(awk '{print $22}' /proc/$NPID/stat) uptime=$(cut -d' ' -f1 /proc/uptime)"
  tr '\0' '\n' < /proc/$NPID/environ | grep -E '^(MESAPPS_|KO_HOME)'
  ls -l /proc/$NPID/fd 2>/dev/null | awk '{print $NF}' | grep -v -E '^(socket|pipe|anon_inode):' | sort | uniq -c | sort -rn | head -40
fi

sec "10. Fonts and locale on the system"
run sh -c 'ls /usr/local/Kobo/fonts /usr/share/fonts /mnt/onboard/fonts 2>/dev/null | head -60'
run sh -c 'ls /usr/lib/locale /usr/share/zoneinfo 2>/dev/null | head; cat /etc/TZ 2>/dev/null; date'

sec "done"
date
sync
