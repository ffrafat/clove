#!/bin/sh
# Installs, updates or removes Clove. A new download in the clove folder next to this file comes first; otherwise the installed one runs.
A="${0%/*}"; P="$A/clove/clove"; L="$A/clove/log.txt"
[ -f "$P" ] || { P=/mnt/mmc/CFW/clove/clove; L=/mnt/mmc/CFW/clove/setup.txt; }
export CLOVE_SELF="$P" HOME_STATE="$A/reader/state"
"$P" setup /mnt/mmc /misc fonts "$@" > "$L" 2>&1
