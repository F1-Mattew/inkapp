#!/bin/sh
# mac-probe.sh - read what the Kobo exposes over USB, on macOS (or Linux).
#   sh mac-probe.sh            -> read-only report in ./kobo-usb-report.txt
#   sh mac-probe.sh --install  -> also copies kobo-probe.sh to the Kobo and adds a NickelMenu entry
# Account data is redacted: passwords, tokens, keys, e-mails, user ids.

K="${KOBO:-}"
[ -z "$K" ] && for d in /Volumes/KOBOeReader /media/*/KOBOeReader /run/media/*/KOBOeReader; do [ -d "$d/.kobo" ] && K="$d" && break; done
[ -z "$K" ] && { echo "Kobo drive not found. Plug it in, tap Connect, or run: KOBO=/path/to/drive sh $0"; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/kobo-usb-report.txt"
redact() { sed -E 's/((pass|psk|token|secret|key|cookie|auth|session|email|e-mail|userid|user_id|UserKey|UserID|deviceId)[^=]*=).*/\1<redacted>/I'; }

{
echo "drive: $K"; date
echo; echo "== .kobo/version  (serial, firmware, ..., product id)"
cat "$K/.kobo/version" | awk -F, '{ $1="<serial redacted>"; print }' OFS=,
echo; echo "== affiliate / device files"
for f in affiliate.conf device.conf; do [ -f "$K/.kobo/$f" ] && { echo "--- $f"; redact < "$K/.kobo/$f"; }; done
echo; echo "== Kobo eReader.conf (redacted, sections + non-secret keys)"
redact < "$K/.kobo/Kobo/Kobo eReader.conf"
echo; echo "== .kobo tree (2 levels, sizes)"
( cd "$K/.kobo" && find . -maxdepth 2 -exec ls -ld {} \; 2>/dev/null | awk '{print $5, $NF}' )
echo; echo "== hidden top-level folders and homebrew"
ls -la "$K" "$K/.adds" 2>/dev/null
[ -d "$K/.adds/nm" ] && { echo "--- NickelMenu config"; cat "$K/.adds/nm/"* 2>/dev/null | redact; }
echo; echo "== recently written files under .kobo (notebooks, caches) - last 40"
find "$K/.kobo" -type f -exec ls -lT {} \; 2>/dev/null | sort -k6,9 | tail -40 | awk '{print $5, $6, $7, $8, $9, $NF}'
echo; echo "== KoboReader.sqlite: schema only, no content"
DB="$K/.kobo/KoboReader.sqlite"
if command -v sqlite3 >/dev/null && [ -f "$DB" ]; then
  T="$(mktemp -d)/kr.sqlite"; cp "$DB" "$T"          # never open the device's copy
  sqlite3 "$T" "PRAGMA user_version;" | sed 's/^/user_version: /'
  sqlite3 "$T" "SELECT * FROM DbVersion;" 2>/dev/null | sed 's/^/DbVersion: /'
  echo "--- row counts"
  for t in $(sqlite3 "$T" "SELECT name FROM sqlite_master WHERE type='table' ORDER BY name;"); do
    echo "$t: $(sqlite3 "$T" "SELECT COUNT(*) FROM \"$t\";")"; done
  echo "--- schema"; sqlite3 "$T" ".schema"
  echo "--- content types and mime types (no titles)"
  sqlite3 "$T" "SELECT ContentType, MimeType, COUNT(*) FROM content GROUP BY 1,2;" 2>/dev/null
  rm -f "$T"
else echo "sqlite3 not found or no database"; fi
} > "$OUT" 2>&1
echo "report: $OUT"

if [ "$1" = "--install" ]; then
  mkdir -p "$K/.adds/probe" && cp "$HERE/kobo-probe.sh" "$K/.adds/probe/" && chmod +x "$K/.adds/probe/kobo-probe.sh"
  if [ -d "$K/.adds/nm" ]; then
    printf 'menu_item :main :Probe device :cmd_spawn :quiet :exec /mnt/onboard/.adds/probe/kobo-probe.sh\n' > "$K/.adds/nm/probe"
    echo "installed: NickelMenu > Probe device. Eject, run it, plug back in, read .adds/probe/probe-*.txt"
  else
    echo "copied to .adds/probe/, but NickelMenu is not installed (.adds/nm missing): launch it another way"
  fi
fi
