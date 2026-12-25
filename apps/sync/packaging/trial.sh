# trial.sh - the first starts after an update. Every start script of inkapp
# reads this file (". trial.sh"), with ADDS (.adds) and APP (its name) set.
#
# - An installation cut short is finished first.
# - Until an app has drawn its screen once since the update, INKAPP_TRIAL names
#   a file that the app deletes when it does (core/src/platform/session.c). If
#   it is still there after two starts, the app does not work: the version
#   before comes back, and the script starts again.
UPD="$ADDS/.inkapp-update"
unset INKAPP_TRIAL

# inkapp_update VERB: runs the Sync helper, from a copy: it may replace itself
inkapp_update() {
	for H in "$UPD/old/inkapp/sync/inkapp-sync" "$ADDS/inkapp/sync/inkapp-sync"; do
		[ -f "$H" ] || continue
		mkdir -p "$UPD_RUN" && cp -f "$H" "$UPD_RUN/helper" || continue
		"$UPD_RUN/helper" "$1" --adds "$ADDS" --config "$ADDS/inkapp/sync/data/config.txt" --run "$UPD_RUN" \
			--log "$ADDS/inkapp/sync/data/sync.log" < /dev/null > /dev/null 2>&1 && return 0
	done
	return 1
}

if [ -d "$UPD" ]; then
	UPD_RUN="${INKAPP_SYNC_RUN:-/tmp/inkapp-sync}/trial"
	if [ -f "$UPD/ready" ] && inkapp_update install; then
		exec /bin/sh "$0" "$@"
	fi
	TRIAL="$UPD/trial-$APP"
	if [ -f "$TRIAL" ]; then
		if [ "$(wc -l < "$TRIAL")" -ge 2 ]; then
			BAD="$(cat "$ADDS/inkapp/version.txt")"
			rm -f "$UPD"/trial-*
			if inkapp_update undo; then
				echo "$BAD" > "$UPD/reverted"
				exec /bin/sh "$0" "$@"
			fi
		else
			echo start >> "$TRIAL"
			export INKAPP_TRIAL="$TRIAL"
		fi
	fi
fi
