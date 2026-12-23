#!/bin/bash
# The two full courses follow one another: no chapter may use a notion that a
# later one teaches (tests/notions.txt), or send the reader to a later chapter.
set -u
cd "$(dirname "$0")/.." || exit 1
C=apps/math/content/courses
bad=0

lessons=() # course/lesson, in reading order; a chapter is a lesson and its exercises (-ex1, -ex2)
for course in school-courses to-neural-networks; do
	while read -r f; do lessons+=("$course/${f%.lesson}"); done < <(sed -n 's/^lesson: *//p' "$C/$course/course.txt")
done
chapter_index() { # place of a chapter's lesson, or nothing
	local i
	for i in "${!lessons[@]}"; do [ "${lessons[$i]}" = "$1" ] && { echo "$i"; return; }; done
}

# The text the reader sees, without the announcements in *italics*, as lines "place:text".
text=$(mktemp)
trap 'rm -f "$text"' EXIT
for i in "${!lessons[@]}"; do sed "s/^/$i:/" "$C/${lessons[$i]}.lesson"; done |
	grep -vE '^[0-9]+:(#|id:|see:|lab:|summary:|minutes:)' |
	sed -E 's/\*\*/\x01/g; s/\*[^*]*\*//g; s/\x01/**/g' > "$text"

n=0
while IFS='|' read -r notion chapter regex; do
	case $notion in '#'* | '') continue ;; esac
	read -r notion <<< "$notion"
	read -r chapter <<< "$chapter"
	regex=${regex# }
	at=$(chapter_index "$chapter")
	[ -n "$at" ] || { echo "FAIL $notion: no chapter $chapter"; bad=1; continue; }
	n=$((n + 1))
	hits=$(grep -E -- "$regex" "$text")
	grep -q "^$at:" <<< "$hits" || { echo "FAIL $notion: $chapter does not contain it"; bad=1; }
	while IFS=: read -r i line; do
		[ -n "$i" ] && [ "$i" -lt "$at" ] || break # the lines are in reading order
		echo "FAIL $notion: used in ${lessons[$i]}, taught later in $chapter: ${line:0:150}"
		bad=1
	done <<< "$hits"
done < tests/notions.txt

for i in "${!lessons[@]}"; do
	while read -r target; do
		at=$(chapter_index "$target")
		if [ -z "$at" ] || [ "$at" -gt "$i" ]; then echo "FAIL ${lessons[$i]}: 'see: $target' is not an earlier chapter"; bad=1; fi
	done < <(sed -n 's/^see: *//p' "$C/${lessons[$i]}.lesson")
done

[ $bad = 0 ] && echo "full courses: ${#lessons[@]} lessons, $n notions, each taught before it is used"
exit $bad
