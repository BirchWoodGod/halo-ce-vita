#!/bin/bash
# SPDX-FileCopyrightText: 2026 Milenko x Horrible Dev
# SPDX-License-Identifier: GPL-3.0-or-later
#
# tools/crash_symbols.sh <version> <build> [--arch arm64|x86_64] <calls or a report's file>...
#
# Names a crash report's calls with a release's symbols: fetches
# chupathingyce-<build>-symbols.zip from the release's debug pre-release
# v<version>-debug (from 0.9.3a), or from v<version> itself (0.9.3), once;
# kept in $CRASH_SYMBOLS_DIR, default ~/.cache/chupathingy-symbols. Then runs
# tools/symbolize_crash.py with the build's PDB, Linux program or .dSYM.
# docs/crash-symbols.md has the builds and what the answer means.
#
#   tools/crash_symbols.sh 0.9.3 windows64-release chupathingy.exe+0x56f51 +0x9da92
#   tools/crash_symbols.sh 0.9.3 linux64-release report.txt
#   tools/crash_symbols.sh 0.9.3 macos-release --arch arm64 +0x1a2b3c
#
# Needs curl, unzip, python3 and llvm-symbolizer in the PATH.
set -euo pipefail

if [ $# -lt 3 ]; then
	sed -n '5,18p' "$0" | sed 's/^# \{0,1\}//'
	exit 2
fi
version=${1#v}
build=$2
shift 2
case "$version$build" in
*[!A-Za-z0-9._+-]*) echo "crash_symbols: bad version or build" >&2; exit 2 ;;
esac

here=$(cd "$(dirname "$0")" && pwd)
folder=${CRASH_SYMBOLS_DIR:-$HOME/.cache/chupathingy-symbols}/$version/$build
if [ ! -f "$folder/build-ids.txt" ]; then
	name=chupathingyce-$build-symbols.zip
	mkdir -p "$folder"
	found=
	for tag in "v$version-debug" "v$version"; do
		echo "fetching $name from $tag" >&2
		if curl -fsSL -o "$folder/$name" "https://github.com/ChupathingyCE/chupathingyce/releases/download/$tag/$name"; then
			found=$tag
			break
		fi
	done
	if [ -z "$found" ]; then
		rm -rf "$folder"
		echo "crash_symbols: neither v$version-debug nor v$version has $name (releases from 0.9.3 have them; older ones are in the maintainers' private set)" >&2
		exit 1
	fi
	unzip -q -o "$folder/$name" -d "$folder"
	rm "$folder/$name"
fi

# (the first program build-ids.txt names: a Windows program's PDB beside it,
# a .dSYM, or the Linux program itself)
program=$(awk '!/^#/ && NF { print $1; exit }' "$folder/build-ids.txt")
case "$program" in
*.exe) symbols=$folder/${program%.exe}.pdb ;;
*) symbols=$folder/$program ;;
esac
[ -e "$symbols" ] || { echo "crash_symbols: $symbols is missing" >&2; exit 1; }
exec python3 "$here/symbolize_crash.py" --symbols "$symbols" "$@"
