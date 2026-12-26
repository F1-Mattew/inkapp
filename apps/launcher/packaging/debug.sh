# debug.sh - the debug version of inkapp (docs/debug.md): the same programs,
# with the check of the tablet, the tools of debug-apps.txt and the system
# trace. Every start script reads this file (". debug.sh"), with ADDS (.adds)
# set. "--debug" or "--record" turns it on, for the programs it starts too;
# without them nothing here runs.
#
# The trace goes to one file (default below; INKAPP_TRACE=off for none). It
# holds touch positions and the names of the books Nickel opens; it never
# leaves the Kobo.
for ARG in "$@"; do
	case "$ARG" in --debug | --record) export INKAPP_DEBUG=1 ;; esac
done
if [ -n "$INKAPP_DEBUG" ]; then
	export INKAPP_TRACE="${INKAPP_TRACE:-$ADDS/inkapp-trace/trace.log}"
	if [ "$INKAPP_TRACE" != off ]; then
		mkdir -p "$(dirname "$INKAPP_TRACE")"
		"$ADDS/inkapp/inkapp-traced" > /dev/null 2>&1 & # one at a time: a second one quits
	fi
fi
trace() {
	[ "${INKAPP_TRACE:-off}" = off ] || echo "$(date '+%Y-%m-%d %H:%M:%S.000') b=$(cut -d' ' -f1 /proc/uptime) $(basename "$0")[$$] script $*" >> "$INKAPP_TRACE"
}
